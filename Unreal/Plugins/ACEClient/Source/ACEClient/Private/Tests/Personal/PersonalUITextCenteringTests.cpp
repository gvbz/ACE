#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Brushes/SlateColorBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"

namespace PersonalUITextCenteringTests
{
	using PersonalUISizes::ESize;
	using PersonalUISizes::EText;

	FString PictureDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUIPictures="), Dir) ? Dir : FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI");
	}

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[FMath::Clamp(Y, 0, H - 1) * W + FMath::Clamp(X, 0, W - 1)]; }
		float Luma(int32 X, int32 Y) const { const FColor C = At(X, Y); return 0.299f * C.R + 0.587f * C.G + 0.114f * C.B; }
	};

	/** Renders a root (an SDPIScaler at 1 around the content) that may be rendered again. */
	FPicture RenderRoot(const TSharedRef<SWidget>& Root, FIntPoint Size)
	{
		FPicture Out;
		FWidgetRenderer Renderer(true, true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(FVector2D(Size), TF_Bilinear, false);
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			Renderer.DrawWidget(Target, Root, FVector2D(Size), 0.f);
		}
		FlushRenderingCommands();
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Out.Pixels);
		Out.W = Size.X;
		Out.H = Size.Y;
		Target->ReleaseResource();
		return Out;
	}

	FPicture Render(const TSharedRef<SWidget>& Content, FIntPoint Size)
	{
		return RenderRoot(SNew(SDPIScaler).DPIScale(1.f)[Content], Size);
	}

	bool SavePng(const FString& Path, const FPicture& Picture)
	{
		TArray<FColor> Opaque = Picture.Pixels;
		for (FColor& P : Opaque)
		{
			P.A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Picture.W, Picture.H, Opaque, Png);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveArrayToFile(Png, *Path);
	}

	const FColor GroundColor(0x30, 0x30, 0x34);

	/** On the references' ground (#303034), or on a ground whose color can change between renders, at the step, from the top left. */
	TSharedRef<SWidget> OnGround(const TSharedRef<SWidget>& Content, const TSharedPtr<FLinearColor>& Color = nullptr)
	{
		static const FSlateColorBrush White(FLinearColor::White);
		const TAttribute<FSlateColor> Tint = Color ? TAttribute<FSlateColor>::CreateLambda([Color] { return FSlateColor(*Color); })
			: TAttribute<FSlateColor>(FSlateColor(FLinearColor(GroundColor)));
		return SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&White).BorderBackgroundColor(Tint).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[SNew(SPersonalUISnapCenter)[Content]]];
	}

	/** The same picture on a black and on a white ground: how much each pixel covers its ground. */
	struct FCoverPictures
	{
		FPicture Black;
		FPicture White;
		bool IsSet() const { return Black.W > 0 && White.W > 0; }
		/** 0 (the ground shows) to 1 (covered), from the linear colors: on black a c; on white a c + (1 - a). */
		double At(int32 X, int32 Y) const
		{
			const FLinearColor B = FLinearColor::FromSRGBColor(Black.At(X, Y)), W = FLinearColor::FromSRGBColor(White.At(X, Y));
			return FMath::Clamp(1.0 - ((W.R - B.R) + (W.G - B.G) + (W.B - B.B)) / 3.0, 0.0, 1.0);
		}
	};

	/** Renders a root on black and on white (the ground's color changed between renders). */
	FCoverPictures RenderCover(const TSharedRef<SWidget>& Root, const TSharedPtr<FLinearColor>& Color, FIntPoint Size)
	{
		const FLinearColor Was = *Color;
		FCoverPictures Out;
		*Color = FLinearColor::Black;
		Out.Black = RenderRoot(Root, Size);
		*Color = FLinearColor::White;
		Out.White = RenderRoot(Root, Size);
		*Color = Was;
		return Out;
	}

	/** Where a piece covers its ground, top and bottom, on five columns around the box's middle; partly covered rows counted. Absolute y. */
	bool CoverExtent(const FCoverPictures& Cover, const FIntRect& Box, double& Top, double& Bottom)
	{
		TArray<double> Tops, Bottoms;
		for (int32 I = -2; I <= 2; ++I)
		{
			const int32 X = (Box.Min.X + Box.Max.X) / 2 + I * FMath::Max(1, Box.Width() / 12);
			int32 First = Box.Min.Y - 3;
			while (First < Box.Max.Y + 3 && Cover.At(X, First) < 0.02)
			{
				++First;
			}
			int32 Last = Box.Max.Y + 3;
			while (Last > First && Cover.At(X, Last) < 0.02)
			{
				--Last;
			}
			if (First >= Last)
			{
				continue;
			}
			const double A = Cover.At(X, First), B = Cover.At(X, Last);
			Tops.Add(A >= 0.98 ? double(First) : First + 1.0 - A);
			Bottoms.Add(B >= 0.98 ? double(Last + 1) : Last + B);
		}
		if (Tops.Num() < 3)
		{
			return false;
		}
		Tops.Sort();
		Bottoms.Sort();
		Top = Tops[Tops.Num() / 2];
		Bottom = Bottoms[Bottoms.Num() / 2];
		return true;
	}

	FIntRect RectOf(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget)
		{
			return FIntRect();
		}
		const FGeometry& G = Widget->GetPaintSpaceGeometry();
		const FVector2f P = G.GetAbsolutePosition(), S = G.GetAbsoluteSize();
		const FIntPoint Min(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y));
		return FIntRect(Min, Min + FIntPoint(FMath::RoundToInt(S.X), FMath::RoundToInt(S.Y)));
	}

	struct FCaps
	{
		bool bFound = false;
		double Top = 0.0;
		double Bottom = 0.0;
		int32 Columns = 0;
		/** The glyphs' columns. */
		int32 MinX = 0;
		int32 MaxX = 0;
		double Middle() const { return (Top + Bottom) / 2.0; }
	};

	/**
	 * The capitals of a light one-line text (HHHH) in Area, from the drawn glyphs, cap top to baseline: on each of the H's stem
	 * columns, the first fully covered row less the covered part of the rows above it (solved against the ground beside the
	 * text and the darkening an outline gives next to it), and the baseline under the last row the glyph covers at least half
	 * (the shadow below does not count as glyph). Averaged over the stem columns.
	 */
	FCaps MeasureCaps(const FPicture& P, const FIntRect& Area)
	{
		FCaps Caps;
		const int32 X0 = FMath::Max(0, Area.Min.X), X1 = FMath::Min(P.W, Area.Max.X);
		const int32 Y0 = FMath::Max(0, Area.Min.Y), Y1 = FMath::Min(P.H, Area.Max.Y);
		if (X1 - X0 < 8 || Y1 - Y0 < 4)
		{
			return Caps;
		}
		// The row's ground: its median (the text covers well under half of every row).
		TArray<float> RowGround;
		for (int32 Y = Y0; Y < Y1; ++Y)
		{
			TArray<float> Row;
			for (int32 X = X0; X < X1; ++X)
			{
				Row.Add(P.Luma(X, Y));
			}
			Row.Sort();
			RowGround.Add(Row[Row.Num() / 2]);
		}
		int32 MinX = MAX_int32, MaxX = MIN_int32, MinY = MAX_int32, MaxY = MIN_int32;
		for (int32 Y = Y0; Y < Y1; ++Y)
		{
			for (int32 X = X0; X < X1; ++X)
			{
				if (P.Luma(X, Y) > RowGround[Y - Y0] + 60.f)
				{
					MinX = FMath::Min(MinX, X);
					MaxX = FMath::Max(MaxX, X);
					MinY = FMath::Min(MinY, Y);
					MaxY = FMath::Max(MaxY, Y);
				}
			}
		}
		if (MinX > MaxX)
		{
			return Caps;
		}
		Caps.MinX = MinX;
		Caps.MaxX = MaxX;
		// The ground beside the text, per row: 2 to 4 px left and right of it.
		auto Ground = [&](int32 Y)
		{
			float Sum = 0.f;
			int32 N = 0;
			for (const int32 X : {MinX - 4, MinX - 3, MinX - 2, MaxX + 2, MaxX + 3, MaxX + 4})
			{
				if (X >= X0 && X < X1 && Y >= 0 && Y < P.H)
				{
					Sum += P.Luma(X, Y);
					++N;
				}
			}
			return N ? Sum / N : 0.f;
		};
		const int32 Height = MaxY - MinY + 1;
		struct FColumn
		{
			int32 X;
			float Plateau;
		};
		TArray<FColumn> Stems;
		float Best = 0.f;
		for (int32 X = MinX; X <= MaxX; ++X)
		{
			TArray<float> Lit;
			for (int32 Y = MinY; Y <= MaxY; ++Y)
			{
				const float D = P.Luma(X, Y) - Ground(Y);
				if (D > 60.f)
				{
					Lit.Add(D);
				}
			}
			if (Lit.Num() >= 0.7f * Height)
			{
				Lit.Sort();
				Stems.Add({X, Lit[Lit.Num() / 2]});
				Best = FMath::Max(Best, Lit[Lit.Num() / 2]);
			}
		}
		// Coverage of a partly covered row: v = a I + (1 - a) g (1 - q / a), with q the darkening of the row beside it (outside the
		// glyph), which a shadow or an outline gives in proportion to this row's coverage.
		auto Cover = [](float V, float I, float G, float Q)
		{
			const double A = I - G, B = G * (1.0 + Q) - V, C = -G * Q;
			if (A < 1.0)
			{
				return 0.0;
			}
			const double Disc = FMath::Max(0.0, B * B - 4.0 * A * C);
			return FMath::Clamp((-B + FMath::Sqrt(Disc)) / (2.0 * A), 0.0, 1.0);
		};
		double SumTop = 0.0, SumBottom = 0.0;
		for (const FColumn& Stem : Stems)
		{
			if (Stem.Plateau < 0.85f * Best)
			{
				continue;
			}
			const int32 X = Stem.X;
			// The longest run of lit rows.
			int32 RunA = -1, RunB = -2;
			for (int32 Y = MinY; Y <= MaxY; ++Y)
			{
				if (P.Luma(X, Y) - Ground(Y) <= 60.f)
				{
					continue;
				}
				int32 E = Y;
				while (E + 1 <= MaxY && P.Luma(X, E + 1) - Ground(E + 1) > 60.f)
				{
					++E;
				}
				if (E - Y > RunB - RunA)
				{
					RunA = Y;
					RunB = E;
				}
				Y = E;
			}
			if (RunB - RunA < 2)
			{
				continue;
			}
			TArray<float> Mid;
			for (int32 Y = RunA + 1; Y < RunB; ++Y)
			{
				Mid.Add(P.Luma(X, Y));
			}
			Mid.Sort();
			const float I = Mid[Mid.Num() / 2];
			// Rows lit at all above and below the run.
			int32 TopA = RunA, BotB = RunB;
			while (TopA - 1 >= Y0 && P.Luma(X, TopA - 1) - Ground(TopA - 1) > 3.f)
			{
				--TopA;
			}
			while (BotB + 1 < Y1 && P.Luma(X, BotB + 1) - Ground(BotB + 1) > 3.f)
			{
				++BotB;
			}
			auto Darkening = [&](int32 Y) { const float G = Ground(Y); return G > 1.f ? FMath::Clamp(1.f - P.Luma(X, Y) / G, 0.f, 1.f) : 0.f; };
			// Top: the first fully covered row, less the covered part of the rows above it.
			double Top = 0.0;
			{
				int32 Y = TopA;
				double Partial = 0.0;
				for (; Y <= BotB; ++Y)
				{
					const double A = Cover(P.Luma(X, Y), I, Ground(Y), Y == TopA ? Darkening(Y - 1) : 0.f);
					if (A >= 0.95)
					{
						break;
					}
					Partial += A;
				}
				Top = Y - Partial;
			}
			// Bottom: the baseline, on a whole pixel: the foot of the last row the glyph covers at least half. (The H's serifs reach
			// 6 font units under it; the capitals are measured from their top to the baseline.)
			double Bottom = 0.0;
			for (int32 Y = BotB; Y >= TopA; --Y)
			{
				if (Cover(P.Luma(X, Y), I, Ground(Y), Y == BotB ? Darkening(Y + 1) : 0.f) >= 0.5)
				{
					Bottom = Y + 1;
					break;
				}
			}
			SumTop += Top;
			SumBottom += Bottom;
			++Caps.Columns;
		}
		if (Caps.Columns > 0)
		{
			Caps.bFound = true;
			Caps.Top = SumTop / Caps.Columns;
			Caps.Bottom = SumBottom / Caps.Columns;
		}
		return Caps;
	}

	// ---------------------------------------------------------------------------------------------------------------------
	// The inside from the drawn pixels, on columns clear of the text.

	float LumaOf(const FColor& C) { return 0.299f * C.R + 0.587f * C.G + 0.114f * C.B; }

	float Distance(const FColor& A, const FColor& B)
	{
		return float(FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B)));
	}

	/** How much of pixel V is color L rather than the color G next to it, 0 to 1. */
	double Coverage(const FColor& V, const FColor& L, const FColor& G)
	{
		const double DR = L.R - G.R, DG = L.G - G.G, DB = L.B - G.B;
		const double Den = DR * DR + DG * DG + DB * DB;
		if (Den < 1.0)
		{
			return 0.0;
		}
		return FMath::Clamp(((V.R - G.R) * DR + (V.G - G.G) * DG + (V.B - G.B) * DB) / Den, 0.0, 1.0);
	}

	/** A column of the picture from Y0 to Y1 (exclusive). */
	struct FProfile
	{
		int32 Y0 = 0;
		TArray<FColor> C;
		int32 Num() const { return C.Num(); }
	};

	FProfile Column(const FPicture& P, int32 X, int32 Y0, int32 Y1)
	{
		FProfile Out;
		Out.Y0 = Y0;
		for (int32 Y = Y0; Y < Y1; ++Y)
		{
			Out.C.Add(P.At(X, Y));
		}
		return Out;
	}

	constexpr float LineTolerance = 30.f;

	/** The inner edge of a frame's top line (the brightest run in the top two fifths), partly covered row counted; absolute y. */
	bool TopLineInner(const FProfile& Pr, double& Out)
	{
		const int32 N = Pr.Num();
		int32 Best = 0;
		for (int32 Y = 0; Y < N * 2 / 5; ++Y)
		{
			Best = LumaOf(Pr.C[Y]) > LumaOf(Pr.C[Best]) ? Y : Best;
		}
		int32 End = Best;
		while (End + 1 < N && Distance(Pr.C[End + 1], Pr.C[Best]) < LineTolerance)
		{
			++End;
		}
		if (End + 2 >= N)
		{
			return false;
		}
		Out = Pr.Y0 + End + 1 + Coverage(Pr.C[End + 1], Pr.C[End], Pr.C[End + 2]);
		return true;
	}

	/** The inner edge (top) of a frame's bottom line (the brightest run in the bottom two fifths); absolute y. */
	bool BottomLineInner(const FProfile& Pr, double& Out)
	{
		const int32 N = Pr.Num();
		int32 Best = N - 1;
		for (int32 Y = N - 1; Y > N * 3 / 5; --Y)
		{
			Best = LumaOf(Pr.C[Y]) > LumaOf(Pr.C[Best]) ? Y : Best;
		}
		int32 Start = Best;
		while (Start - 1 >= 0 && Distance(Pr.C[Start - 1], Pr.C[Best]) < LineTolerance)
		{
			--Start;
		}
		if (Start < 2)
		{
			return false;
		}
		Out = Pr.Y0 + Start - Coverage(Pr.C[Start - 1], Pr.C[Start], Pr.C[Start - 2]);
		return true;
	}

	/** Up to Count columns in the box clear of the text (4 px from its glyphs) and of the box's edges, nearest the box's middle. */
	TArray<int32> FreeColumns(const FIntRect& Box, int32 ClearLeft, int32 ClearRight, int32 TextMinX, int32 TextMaxX, int32 Count = 5)
	{
		TArray<int32> Free;
		for (int32 X = Box.Min.X + ClearLeft; X < Box.Max.X - ClearRight; ++X)
		{
			if (X < TextMinX - 4 || X > TextMaxX + 4)
			{
				Free.Add(X);
			}
		}
		const int32 Mid = (Box.Min.X + Box.Max.X) / 2;
		Free.Sort([Mid](int32 A, int32 B) { return FMath::Abs(A - Mid) < FMath::Abs(B - Mid); });
		if (Free.Num() > Count)
		{
			Free.SetNum(Count);
		}
		return Free;
	}

	double MedianOf(TArray<double> Values)
	{
		Values.Sort();
		return Values.Num() ? Values[Values.Num() / 2] : 0.0;
	}

	enum class EInside : uint8
	{
		/** Between the inner edges of the frame's top and bottom lines. */
		Frame,
		/** The window title: from the window frame's inner edge (its dark inner outline included) to the title line's top. */
		Title,
		/** A text area's first line: the capitals' band 6 css px below the frame's top line. */
		AreaFirstLine,
		/**
		 * Where the piece covers the ground under it (drawn on black and on white), less Inset at the top and the bottom: tabs and
		 * list rows on the plain ground, and green rows drawn alone (in their list, their dark edge rows are too close to the
		 * list's ground to find).
		 */
		Extent,
		/** A stone row in a list or menu: below the line above it (or the frame's top line) to the line below (or the frame's bottom line). */
		StoneRow,
	};

	/** A piece with one line of HHHH, and how to find the inside its text is centered in. */
	struct FPiece
	{
		FString Name;
		TSharedPtr<SWidget> Widget;
		/** The box the inside is looked for in, when it is not the widget (the window's title bar). */
		TFunction<FIntRect()> Box;
		EInside Kind = EInside::Frame;
		/** Pixels left out at the left and right of the box (frames, arrows, corners). */
		int32 ClearLeft = 0;
		int32 ClearRight = 0;
		/** Extent: px inside the piece's top and foot (tabs: 4 css). */
		float Inset = 0.f;
		/** Green rows: the same row made again, to be drawn alone. */
		TFunction<TSharedRef<SWidget>()> MakeAlone;
		/** Stone rows: the list or menu, the row's index and the number of rows. */
		TSharedPtr<SWidget> List;
		int32 RowIndex = 0;
		int32 RowCount = 1;
		/** The inside by the whole-pixel layout box (as prompt 1 measured it), from the box's top: for the report. */
		float LayoutTop = 0.f;
		float LayoutHeight = 0.f;
		/** The inside the client centers the text in, from the box's top (the piece's InsidePx). */
		PersonalUIFrame::FSpan Client;
		/** The text's font, for its cap height. */
		FSlateFontInfo Font;
	};

	/** The dark lines between stone rows: runs of black rows (the line is drawn on whole pixels, #000). */
	struct FRun
	{
		int32 Start = 0;
		int32 End = 0; // exclusive
	};

	TArray<FRun> DarkRuns(const FProfile& Pr, int32 From, int32 To)
	{
		TArray<FRun> Runs;
		for (int32 Y = FMath::Max(0, From - Pr.Y0); Y < FMath::Min(Pr.Num(), To - Pr.Y0); ++Y)
		{
			if (LumaOf(Pr.C[Y]) > 2.5f)
			{
				continue;
			}
			FRun Run{Pr.Y0 + Y, Pr.Y0 + Y + 1};
			while (Y + 1 < Pr.Num() && Pr.Y0 + Y + 1 < To && LumaOf(Pr.C[Y + 1]) <= 2.5f)
			{
				++Y;
				Run.End = Pr.Y0 + Y + 1;
			}
			Runs.Add(Run);
		}
		return Runs;
	}

	/** A list's or menu's frame and the black lines between its rows, on columns clear of the rows' text. */
	struct FListLines
	{
		bool bFound = false;
		double FrameTop = 0.0;
		double FrameBottom = 0.0;
		TArray<FRun> Lines;
		int32 Columns = 0;
		/** The columns disagree. */
		bool bMixed = false;
	};

	FListLines MeasureList(const FPicture& P, const FIntRect& List, int32 FromX, int32 ToX)
	{
		FListLines Out;
		TArray<double> Tops, Bottoms;
		TArray<TArray<FRun>> AllRuns;
		for (int32 I = 0; I < 5; ++I)
		{
			const int32 X = FromX + (ToX - FromX) * (2 * I + 1) / 10;
			const FProfile Pr = Column(P, X, List.Min.Y - 2, List.Max.Y + 2);
			double Top = 0.0, Bottom = 0.0;
			if (!TopLineInner(Pr, Top) || !BottomLineInner(Pr, Bottom))
			{
				continue;
			}
			Tops.Add(Top);
			Bottoms.Add(Bottom);
			AllRuns.Add(DarkRuns(Pr, FMath::FloorToInt(Top), FMath::CeilToInt(Bottom)));
		}
		if (Tops.Num() < 3)
		{
			return Out;
		}
		Out.bFound = true;
		Out.Columns = Tops.Num();
		Out.FrameTop = MedianOf(Tops);
		Out.FrameBottom = MedianOf(Bottoms);
		Out.Lines = AllRuns[0];
		for (const TArray<FRun>& Runs : AllRuns)
		{
			bool bSame = Runs.Num() == Out.Lines.Num();
			for (int32 I = 0; bSame && I < Runs.Num(); ++I)
			{
				bSame = Runs[I].Start == Out.Lines[I].Start && Runs[I].End == Out.Lines[I].End;
			}
			Out.bMixed |= !bSame;
		}
		return Out;
	}
}

// Every piece with a single line of text in a box, at every step, with the text HHHH: the capitals' middle measured on the drawn
// glyphs is within half a device pixel (and a tenth for the measuring) of the middle of the box's inside, the inside measured
// on the drawn pixels: the inner edges of the frame's lines, below a row's line, or the piece against the ground around it.
// Also: the rows of the stone dropdown and the stone menu have exactly one black line between rows and none above the first;
// held looks put the text 1 css px lower.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITextCenteringTest, "ACE.Personal.UI.TextCentering",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITextCenteringTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUITextCenteringTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): skipped."));
		return true;
	}
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIFrame::ResetForTests();
	PersonalUIControls::SetListInPlaceForTests(true);
	ON_SCOPE_EXIT
	{
		PersonalUIControls::SetListInPlaceForTests(false);
		PersonalUIScale::SetTestStep(0);
	};
	const FString Out = PictureDir();
	const FText H = FText::FromString(TEXT("HHHH"));
	TArray<FString> Names;
	TMap<FString, TArray<FString>> Rows;
	TMap<FString, TArray<FString>> LayoutRows;
	TArray<FString> Detail;
	Detail.Add(TEXT("piece | step | drawn inside top, bottom, middle (from the box's top) | layout inside middle | client's inside top, bottom, middle | capitals top, baseline, middle | drawn offset | rule offset (drawn inside) | rule offset (client's inside)"));
	TArray<FString> RowLines;
	RowLines.Add(TEXT("list | step | frame inside (from the list's top) | black lines (from the list's top, thickness) | line px expected | rows' offsets (drawn, rule)"));
	TArray<FString> Held;
	Held.Add(TEXT("piece | step | ready capitals middle | held capitals middle | lower by (px) | expected (1 css px, whole px)"));

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		const float K = Step / 100.f;
		auto Css = [Step](float V) { return PersonalUISizes::CssPx(V, Step); };
		using PersonalUIScale::Units;
		const FSlateFontInfo Body = FPersonalUIStyle::Get().Font(EText::Body);

		// Three pictures: framed pieces; pieces measured against the plain ground (nothing else near them); lists and menus.
		struct FGroup
		{
			FString File;
			TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
			TArray<FPiece> Pieces;
			FIntPoint Size;
		};
		FGroup Framed{TEXT("TextCentering"), SNew(SVerticalBox), {}, FIntPoint(Css(480.f), Css(620.f))};
		FGroup Plain{TEXT("TextCentering_plain"), SNew(SVerticalBox), {}, FIntPoint(Css(320.f), Css(220.f))};
		FGroup Lists{TEXT("TextCentering_lists"), SNew(SVerticalBox), {}, FIntPoint(Css(320.f), Css(700.f))};
		auto Add = [&](FGroup& Group, const TSharedRef<SWidget>& Slot, float BelowCss = 0.f)
		{
			Group.Column->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(Units(Css(16.f)), Units(Css(16.f)), 0.f, Units(Css(BelowCss)))[Slot];
		};

		// The window title, in its bar. The window is as tall as a small real one: a window shorter than its frame's two corners
		// would draw them smaller.
		{
			TSharedPtr<SPersonalUIWindow> Window;
			SAssignNew(Window, SPersonalUIWindow).Title(H).bClose(false).bMinimize(false).InsideWidthPx(Css(300.f))[SNew(SBox).HeightOverride(Units(Css(60.f)))];
			const int32 Bar = PersonalUISizes::Px(ESize::TitleBarHeight, Step);
			FPiece Piece{TEXT("window title")};
			Piece.Widget = Window;
			Piece.Box = [Window] { return RectOf(Window->GetTitleBar()); };
			Piece.Kind = EInside::Title;
			Piece.ClearLeft = Piece.ClearRight = Css(12.f);
			Piece.LayoutHeight = Bar - 2.f * K;
			Piece.Font = FPersonalUIStyle::Get().Font(EText::Title);
			Piece.Client = SPersonalUIWindow::TitleInsidePx(false, Step);
			Add(Framed, Window.ToSharedRef());
			Framed.Pieces.Add(Piece);
		}
		// Buttons of every kind (the ConfirmWindow's among them): inside their frame.
		for (const EPersonalUIButtonColor Color : {EPersonalUIButtonColor::Red, EPersonalUIButtonColor::Grey, EPersonalUIButtonColor::Menu})
		{
			for (const bool bLow : {false, true})
			{
				const TSharedRef<SPersonalUIButton> Button = SNew(SPersonalUIButton).Text(H).Color(Color).bLow(bLow);
				const int32 Frame = PersonalUISizes::Px(bLow ? ESize::ButtonFrameLow : ESize::ButtonFrame, Step);
				FPiece Piece{FString::Printf(TEXT("button %s%s"), Color == EPersonalUIButtonColor::Red ? TEXT("red") : Color == EPersonalUIButtonColor::Grey ? TEXT("grey") : TEXT("menu"),
					bLow ? TEXT(" low") : TEXT(""))};
				Piece.Widget = Button;
				Piece.ClearLeft = Piece.ClearRight = Css(10.f);
				Piece.LayoutTop = float(Frame);
				Piece.LayoutHeight = float(PersonalUISizes::Px(ESize::ButtonHeight, Step) - 2 * Frame);
				Piece.Font = FPersonalUIStyle::Get().Font(EText::Button);
				Piece.Client = SPersonalUIButton::InsidePx(Color, bLow, Step);
				Add(Framed, Button);
				Framed.Pieces.Add(Piece);
			}
		}
		// Text inputs: inside their frame. The text area's first line: its capitals' band 6 css px below the frame's top line.
		for (const EPersonalUIInputKind Kind : {EPersonalUIInputKind::Single, EPersonalUIInputKind::Low, EPersonalUIInputKind::Area})
		{
			const TSharedRef<SPersonalUITextInput> Input = SNew(SPersonalUITextInput).Kind(Kind).Text(H).WidthCss(220).HeightCss(64);
			const int32 Height = Kind == EPersonalUIInputKind::Single ? PersonalUISizes::Px(ESize::ControlHeight, Step) : PersonalUISizes::Px(ESize::InputLowHeight, Step);
			FPiece Piece{Kind == EPersonalUIInputKind::Single ? TEXT("text input") : Kind == EPersonalUIInputKind::Low ? TEXT("text input low") : TEXT("text area, first line")};
			Piece.Widget = Input;
			Piece.Kind = Kind == EPersonalUIInputKind::Area ? EInside::AreaFirstLine : EInside::Frame;
			Piece.ClearLeft = Piece.ClearRight = Css(10.f);
			Piece.LayoutTop = Kind == EPersonalUIInputKind::Area ? 8.f * K : float(Css(2.f));
			Piece.LayoutHeight = Kind == EPersonalUIInputKind::Area ? PersonalUITextCenter::CapHeightPx(Body, Step) : float(Height - 2 * Css(2.f));
			Piece.Font = Body;
			Piece.Client = SPersonalUITextInput::InsidePx(Kind, Kind == EPersonalUIInputKind::Area ? Css(64.f) : Height, Step);
			Add(Framed, Input);
			Framed.Pieces.Add(Piece);
		}

		// List row and tabs, alone on the ground: the piece against the ground (tabs: 4 css px inside its top and its foot).
		{
			const TSharedRef<SPersonalUIListRow> Row = SNew(SPersonalUIListRow).Text(H).WidthCss(200);
			FPiece Piece{TEXT("list row")};
			Piece.Widget = Row;
			Piece.Kind = EInside::Extent;
			Piece.ClearLeft = Piece.ClearRight = Css(10.f);
			Piece.LayoutHeight = float(PersonalUISizes::Px(ESize::ListRowHeight, Step));
			Piece.Font = Body;
			Piece.Client = SPersonalUIListRow::InsidePx(Step);
			Add(Plain, Row);
			Plain.Pieces.Add(Piece);
		}
		for (const bool bSection : {false, true})
		{
			const TSharedRef<SPersonalUITab> Tab = SNew(SPersonalUITab).Text(H).bSection(bSection).bSelected(false);
			FPiece Piece{bSection ? TEXT("section tab") : TEXT("page tab")};
			Piece.Widget = Tab;
			Piece.Kind = EInside::Extent;
			Piece.Inset = 4.f * K;
			Piece.ClearLeft = Piece.ClearRight = Css(11.f);
			Piece.LayoutTop = 4.f * K;
			Piece.LayoutHeight = PersonalUISizes::Px(ESize::TabHeightB2, Step) - 8.f * K;
			Piece.Font = PersonalUIFonts::Font(PersonalUIFonts::Section());
			Piece.Client = SPersonalUITab::InsidePx(bSection, Step);
			Add(Plain, Tab);
			Plain.Pieces.Add(Piece);
		}

		// Dropdowns (the face inside its frame, the arrow left out) open with three rows, and the right-click menus with three rows.
		TArray<TSharedRef<SPersonalUISelect>> Selects;
		for (const bool bGreen : {false, true})
		{
			const TSharedRef<SPersonalUISelect> Select = SNew(SPersonalUISelect).bGreen(bGreen).Options({TEXT("HHHH"), TEXT("HHHH"), TEXT("HHHH")}).Selected(0).WidthCss(190);
			Selects.Add(Select);
			FPiece Face{bGreen ? TEXT("dropdown green") : TEXT("dropdown")};
			Face.Widget = Select->GetFace();
			Face.ClearLeft = Css(10.f);
			Face.ClearRight = Css(34.f);
			Face.LayoutTop = float(Css(2.f));
			Face.LayoutHeight = float(PersonalUISizes::Px(ESize::ControlHeight, Step) - 2 * Css(2.f));
			Face.Font = Body;
			Face.Client = SPersonalUISelectFace::InsidePx(bGreen, Step);
			// The list, under the face, is in place (tests) and painted over the next slot: room for it.
			Add(Lists, Select, 112.f);
			Lists.Pieces.Add(Face);
		}
		TArray<TSharedPtr<SPersonalUIMenu>> Menus;
		for (const bool bGreen : {false, true})
		{
			FPersonalUIMenuItem Item;
			Item.Text = TEXT("HHHH");
			TSharedPtr<SPersonalUIMenu> Menu;
			SAssignNew(Menu, SPersonalUIMenu).bGreen(bGreen).Items({Item, Item, Item});
			Menus.Add(Menu);
			Add(Lists, Menu.ToSharedRef(), 8.f);
		}
		for (const TSharedRef<SPersonalUISelect>& Select : Selects)
		{
			Select->Open();
		}
		ON_SCOPE_EXIT
		{
			for (const TSharedRef<SPersonalUISelect>& Select : Selects)
			{
				Select->Close();
			}
		};
		// The rows, after opening: stone rows between the black lines and the frame, green rows against the ground around them.
		const int32 RowH = PersonalUISizes::Px(ESize::MenuRowHeight, Step);
		const int32 LinePx = PersonalUIFrame::RowLinePx(Step);
		auto AddRows = [&](const FString& What, bool bGreen, const TSharedPtr<SWidget>& List, const TArray<TSharedPtr<SWidget>>& RowWidgets, int32 ClearRight,
			const TFunction<TSharedRef<SWidget>(int32)>& MakeRow)
		{
			for (int32 I = 0; I < RowWidgets.Num(); ++I)
			{
				FPiece Piece{FString::Printf(TEXT("%s row %d"), *What, I + 1)};
				Piece.Widget = RowWidgets[I];
				Piece.Kind = bGreen ? EInside::Extent : EInside::StoneRow;
				if (bGreen)
				{
					Piece.MakeAlone = [MakeRow, I] { return MakeRow(I); };
				}
				else
				{
					Piece.List = List;
				}
				Piece.RowIndex = I;
				Piece.RowCount = RowWidgets.Num();
				Piece.ClearLeft = Css(4.f);
				Piece.ClearRight = ClearRight;
				Piece.LayoutTop = !bGreen && I > 0 ? float(LinePx) : 0.f;
				Piece.LayoutHeight = RowH - Piece.LayoutTop;
				Piece.Font = Body;
				Piece.Client = What.StartsWith(TEXT("menu")) ? SPersonalUIMenuRow::InsidePx(bGreen, I, RowWidgets.Num(), Step)
					: SPersonalUISelectRow::InsidePx(bGreen, I, RowWidgets.Num(), Step);
				Lists.Pieces.Add(Piece);
			}
		};
		for (int32 I = 0; I < Selects.Num(); ++I)
		{
			const TSharedPtr<SPersonalUISelectList> List = Selects[I]->GetList();
			if (!TestTrue(FString::Printf(TEXT("dropdown %d opens with three rows at %d%%"), I, Step), List.IsValid() && List->GetRows().Num() == 3))
			{
				continue;
			}
			TArray<TSharedPtr<SWidget>> RowWidgets;
			for (const TSharedPtr<SPersonalUISelectRow>& Row : List->GetRows())
			{
				RowWidgets.Add(Row);
			}
			const TSharedRef<SPersonalUISelect> Select = Selects[I];
			const int32 Width = Css(190.f) - 2 * Css(4.f);
			AddRows(I == 0 ? TEXT("dropdown") : TEXT("dropdown green"), I == 1, List, RowWidgets, Css(8.f), [Select, Width](int32 Row) -> TSharedRef<SWidget>
			{
				return SNew(SBox).WidthOverride(PersonalUIScale::Units(Width))[SNew(SPersonalUISelectRow).Owner(Select).Index(Row).ListRow(Row).ListRows(3)];
			});
		}
		for (int32 I = 0; I < Menus.Num(); ++I)
		{
			TArray<TSharedPtr<SWidget>> RowWidgets;
			for (const TSharedPtr<SPersonalUIMenuRow>& Row : Menus[I]->GetRows())
			{
				RowWidgets.Add(Row);
			}
			const TSharedPtr<SPersonalUIMenu> Menu = Menus[I];
			const int32 Width = Css(150.f);
			AddRows(I == 0 ? TEXT("menu") : TEXT("menu green"), I == 1, Menus[I], RowWidgets, Css(8.f), [Menu, Width](int32 Row) -> TSharedRef<SWidget>
			{
				return SNew(SBox).WidthOverride(PersonalUIScale::Units(Width))[SNew(SPersonalUIMenuRow).Owner(Menu).Index(Row)];
			});
		}

		for (FGroup* Group : {&Framed, &Plain, &Lists})
		{
			const TSharedPtr<FLinearColor> GroundTint = MakeShared<FLinearColor>(FLinearColor(GroundColor));
			const TSharedRef<SWidget> Root = SNew(SDPIScaler).DPIScale(1.f)[OnGround(SNew(SBox).Padding(0.f)[Group->Column], GroundTint)];
			const FPicture Picture = RenderRoot(Root, Group->Size);
			SavePng(Out / FString::Printf(TEXT("%s_%d.png"), *Group->File, Step), Picture);
			// The plain group again on black and on white: where its pieces cover the ground.
			const FCoverPictures GroupCover = Group == &Plain ? RenderCover(Root, GroundTint, Group->Size) : FCoverPictures();

			// The stone lists' lines, once per list.
			TMap<SWidget*, FListLines> ListLines;
			for (const FPiece& Piece : Group->Pieces)
			{
				if (Piece.Kind != EInside::StoneRow || ListLines.Contains(Piece.List.Get()))
				{
					continue;
				}
				const FIntRect L = RectOf(Piece.List);
				const FListLines Lines = MeasureList(Picture, L, L.Min.X + L.Width() * 55 / 100, L.Max.X - Css(10.f));
				ListLines.Add(Piece.List.Get(), Lines);
				const FString What = Piece.Name.LeftChop(6);
				// Exactly one line between rows, LinePx thick (1 css px in whole pixels), and none above the first row.
				if (TestTrue(FString::Printf(TEXT("%s list at %d%%: frame found"), *What, Step), Lines.bFound))
				{
					TestFalse(FString::Printf(TEXT("%s list at %d%%: the columns agree on the lines"), *What, Step), Lines.bMixed);
					TestEqual(FString::Printf(TEXT("%s list at %d%%: black lines between %d rows"), *What, Step, Piece.RowCount), Lines.Lines.Num(), Piece.RowCount - 1);
					TArray<FString> LineText;
					for (int32 I = 0; I < Lines.Lines.Num(); ++I)
					{
						const FRun& Run = Lines.Lines[I];
						LineText.Add(FString::Printf(TEXT("%d..%d (%d px)"), Run.Start - L.Min.Y, Run.End - L.Min.Y, Run.End - Run.Start));
						TestEqual(FString::Printf(TEXT("%s list at %d%%: line %d thickness"), *What, Step, I + 1), Run.End - Run.Start, LinePx);
						if (I + 1 < Piece.RowCount)
						{
							TestEqual(FString::Printf(TEXT("%s list at %d%%: line %d at the top of row %d"), *What, Step, I + 1, I + 2),
								Run.Start, RectOf(Group->Pieces.FindByPredicate([&](const FPiece& P) { return P.List == Piece.List && P.RowIndex == I + 1; })->Widget).Min.Y);
						}
					}
					const int32 FirstRowTop = RectOf(Piece.Widget).Min.Y;
					TestTrue(FString::Printf(TEXT("%s list at %d%%: no line above the first row"), *What, Step), Lines.Lines.Num() == 0 || Lines.Lines[0].Start > FirstRowTop + RowH / 2);
					RowLines.Add(FString::Printf(TEXT("%s | %d | %.2f..%.2f | %s | %d"), *What, Step, Lines.FrameTop - L.Min.Y, Lines.FrameBottom - L.Min.Y,
						*FString::Join(LineText, TEXT(", ")), LinePx));
				}
			}

			for (const FPiece& Piece : Group->Pieces)
			{
				const FIntRect Box = Piece.Box ? Piece.Box() : RectOf(Piece.Widget);
				// The capitals, looked for inside the box's inside by its layout (a pixel more each way), clear of its frame's lines.
				const int32 LookTop = Box.Min.Y + (Piece.Kind == EInside::AreaFirstLine ? 0 : FMath::Max(0, FMath::FloorToInt(Piece.LayoutTop) - 1));
				const int32 LookBottom = Piece.Kind == EInside::AreaFirstLine ? Box.Min.Y + Css(32.f)
					: FMath::Min(Box.Max.Y, Box.Min.Y + FMath::CeilToInt(Piece.LayoutTop + Piece.LayoutHeight) + 1);
				const FCaps Caps = MeasureCaps(Picture, FIntRect(Box.Min.X + Piece.ClearLeft, LookTop, Box.Max.X - Piece.ClearRight, LookBottom));
				if (!TestTrue(FString::Printf(TEXT("%s at %d%%: capitals found"), *Piece.Name, Step), Caps.bFound))
				{
					continue;
				}
				// The inside, from the drawn pixels.
				double Top = 0.0, Bottom = 0.0;
				bool bInside = false;
				if (Piece.Kind == EInside::StoneRow)
				{
					const FListLines* Lines = ListLines.Find(Piece.List.Get());
					if (Lines && Lines->bFound && Lines->Lines.Num() == Piece.RowCount - 1)
					{
						Top = Piece.RowIndex == 0 ? Lines->FrameTop : double(Lines->Lines[Piece.RowIndex - 1].End);
						Bottom = Piece.RowIndex == Piece.RowCount - 1 ? Lines->FrameBottom : double(Lines->Lines[Piece.RowIndex].Start);
						bInside = true;
					}
				}
				else if (Piece.Kind == EInside::Extent)
				{
					if (Piece.MakeAlone)
					{
						// The row alone, on black and on white; its extent from its own box's top, placed on the row in the list.
						const TSharedRef<SWidget> Alone = Piece.MakeAlone();
						const TSharedPtr<FLinearColor> Tint = MakeShared<FLinearColor>(FLinearColor(GroundColor));
						const TSharedRef<SWidget> AloneRoot = SNew(SDPIScaler).DPIScale(1.f)[OnGround(Alone, Tint)];
						const FIntPoint AloneSize(Css(260.f), Css(60.f));
						RenderRoot(AloneRoot, AloneSize);
						const FCoverPictures Cover = RenderCover(AloneRoot, Tint, AloneSize);
						const FIntRect AloneBox = RectOf(Alone);
						bInside = CoverExtent(Cover, AloneBox, Top, Bottom);
						Top += Box.Min.Y - AloneBox.Min.Y;
						Bottom += Box.Min.Y - AloneBox.Min.Y;
					}
					else if (GroupCover.IsSet())
					{
						bInside = CoverExtent(GroupCover, Box, Top, Bottom);
					}
					Top += Piece.Inset;
					Bottom -= Piece.Inset;
				}
				else
				{
					const TArray<int32> Free = FreeColumns(Box, Piece.ClearLeft, Piece.ClearRight, Caps.MinX, Caps.MaxX);
					TArray<double> Tops, Bottoms;
					for (const int32 X : Free)
					{
						double T = 0.0, B = 0.0;
						bool bOk = false;
						switch (Piece.Kind)
						{
						case EInside::Frame:
						{
							const FProfile Pr = Column(Picture, X, Box.Min.Y - 2, Box.Max.Y + 2);
							bOk = TopLineInner(Pr, T) && BottomLineInner(Pr, B);
							break;
						}
						case EInside::AreaFirstLine:
						{
							const FProfile Pr = Column(Picture, X, Box.Min.Y - 2, Box.Max.Y + 2);
							bOk = TopLineInner(Pr, T);
							T += 6.0 * K;
							B = T + PersonalUITextCenter::CapHeightPx(Piece.Font, Step);
							break;
						}
						case EInside::Title:
						{
							// Up from the bar: the bar's ground, then the frame (its dark inner outline, black, or its gold).
							const int32 FramePx = PersonalUISizes::Px(ESize::FrameThin, Step);
							const FProfile Pr = Column(Picture, X, Box.Min.Y - FramePx - 2, Box.Max.Y + 3);
							const int32 Start = Box.Min.Y + 3 - Pr.Y0;
							const float G = LumaOf(Pr.C[Start]);
							int32 Y = Start;
							while (Y > 0 && FMath::Abs(LumaOf(Pr.C[Y]) - G) <= 1.5f)
							{
								--Y;
							}
							const float V = LumaOf(Pr.C[Y]);
							const double Part = V < G ? (G - V) / FMath::Max(G, 1.f) : Coverage(Pr.C[Y], Pr.C[FMath::Max(0, Y - 1)], Pr.C[Y + 1]);
							T = Pr.Y0 + Y + FMath::Clamp(Part, 0.0, 1.0);
							// The title line's top: the bottom line of the bar.
							FProfile Bar = Column(Picture, X, Box.Min.Y, Box.Max.Y + 3);
							bOk = BottomLineInner(Bar, B);
							break;
						}
						default:
							break;
						}
						if (bOk)
						{
							Tops.Add(T);
							Bottoms.Add(B);
						}
					}
					if (Tops.Num() > 0)
					{
						Top = MedianOf(Tops);
						Bottom = MedianOf(Bottoms);
						bInside = true;
					}
				}
				if (!TestTrue(FString::Printf(TEXT("%s at %d%%: the inside found on the drawn pixels"), *Piece.Name, Step), bInside && Bottom > Top))
				{
					continue;
				}
				const double Inside = (Top + Bottom) / 2.0;
				const double Layout = Box.Min.Y + Piece.LayoutTop + Piece.LayoutHeight / 2.0;
				const double Client = Box.Min.Y + double(Piece.Client.Middle());
				// The drawn glyphs against the drawn inside: within half a pixel, and a tenth for measuring the glyphs (their
				// anti-aliased top edge reads about 0.1 px low).
				// Run 2 (2026-11-29): a tab is its frame and label; its foot is the window's ground, open to the row below it, so its
				// drawn pixels no longer show where it ends. A tab is measured against the inside the client takes from its bake.
				const bool bTab = Piece.Name.EndsWith(TEXT(" tab"));
				const double Offset = Caps.Middle() - (bTab ? Client : Inside);
				// The red button at 80% only: 0.75 px. At 16 css px its baseline lands on a tie (the drawn inside's middle plus half
				// the cap height is 17.52 px), so the capitals draw +0.54 px (+0.64 measured); rounding the other way puts them past
				// the other limit. gvbz accepted it as it is (2026-11-28, "fine for now").
				const bool bRedAt80 = Piece.Name == TEXT("button red") && Step == 80;
				const double Limit = bRedAt80 ? 0.75 : 0.6;
				TestTrue(FString::Printf(TEXT("%s at %d%%: drawn capitals' middle %.2f within %.2f px (and 0.1 px of measuring) of the drawn inside's middle %.2f (offset %+.2f)"),
					*Piece.Name, Step, Caps.Middle(), Limit - 0.1, Inside, Offset), FMath::Abs(Offset) <= Limit + 1e-3);
				// The rule's own place: the capitals over the drawn baseline (a whole pixel), the font's cap height high, against the
				// inside the client takes from the bake: within half a pixel. Against the drawn inside it is reported (the bake's
				// columns and the screen's columns differ by a few hundredths).
				const double RuleOffset = Caps.Bottom - PersonalUITextCenter::CapHeightPx(Piece.Font, Step) / 2.0 - Inside;
				const double RuleClient = Caps.Bottom - PersonalUITextCenter::CapHeightPx(Piece.Font, Step) / 2.0 - Client;
				TestTrue(FString::Printf(TEXT("%s at %d%%: capitals over the baseline %.0f, middle %+.2f px from the client's inside middle %.2f, within 0.5 px"),
					*Piece.Name, Step, Caps.Bottom, RuleClient, Client), FMath::Abs(RuleClient) <= 0.5 + 1e-3);
				if (!Names.Contains(Piece.Name))
				{
					Names.Add(Piece.Name);
				}
				Rows.FindOrAdd(Piece.Name).Add(FString::Printf(TEXT("%+.2f (%+.2f)"), Offset, RuleOffset));
				LayoutRows.FindOrAdd(Piece.Name).Add(FString::Printf(TEXT("%+.2f / %+.2f"), Inside - Layout, Client - Inside));
				Detail.Add(FString::Printf(TEXT("%s | %d | %.2f, %.2f, %.2f | %.2f | %.2f, %.2f, %.2f | %.2f, %.2f, %.2f (%d columns) | %+.2f | %+.2f | %+.2f"), *Piece.Name, Step,
					Top - Box.Min.Y, Bottom - Box.Min.Y, Inside - Box.Min.Y, Layout - Box.Min.Y, Piece.Client.Top, Piece.Client.Bottom, Piece.Client.Middle(),
					Caps.Top - Box.Min.Y, Caps.Bottom - Box.Min.Y, Caps.Middle() - Box.Min.Y, Caps.Columns, Offset, RuleOffset, RuleClient));
			}
		}

		// Held looks: the text 1 css px (in whole pixels) lower than ready, on a B1 button and on a B2 control.
		{
			const int32 Lower = PersonalUISizes::CssPx(1.f, Step);
			auto Measure = [&](const TSharedRef<SWidget>& Widget, int32 ClearX)
			{
				const FPicture Picture = Render(OnGround(Widget), FIntPoint(Css(260.f), Css(80.f)));
				const FIntRect Box = RectOf(Widget);
				return MeasureCaps(Picture, FIntRect(Box.Min.X + ClearX, Box.Min.Y + 2, Box.Max.X - ClearX, Box.Max.Y - 1));
			};
			const FCaps ButtonReady = Measure(SNew(SPersonalUIButton).Text(H).ForceState(EPersonalUIButtonState::Ready), Css(10.f));
			const FCaps ButtonHeld = Measure(SNew(SPersonalUIButton).Text(H).ForceState(EPersonalUIButtonState::Pressed), Css(10.f));
			const FCaps RowReady = Measure(SNew(SPersonalUIListRow).Text(H).WidthCss(200).ForceLook(EPersonalUIPressLook::Ready), Css(10.f));
			const FCaps RowHeld = Measure(SNew(SPersonalUIListRow).Text(H).WidthCss(200).ForceLook(EPersonalUIPressLook::Held), Css(10.f));
			for (const TTuple<const TCHAR*, FCaps, FCaps>& Pair : {MakeTuple(TEXT("button red (B1)"), ButtonReady, ButtonHeld), MakeTuple(TEXT("list row (B2)"), RowReady, RowHeld)})
			{
				const FCaps& A = Pair.Get<1>();
				const FCaps& B = Pair.Get<2>();
				if (!TestTrue(FString::Printf(TEXT("held %s at %d%%: capitals found"), Pair.Get<0>(), Step), A.bFound && B.bFound))
				{
					continue;
				}
				const double By = B.Middle() - A.Middle();
				TestTrue(FString::Printf(TEXT("held %s at %d%%: the text %.2f px lower, %d expected within 0.1"), Pair.Get<0>(), Step, By, Lower), FMath::Abs(By - Lower) <= 0.1 + 1e-3);
				Held.Add(FString::Printf(TEXT("%s | %d | %.2f | %.2f | %+.2f | %d"), Pair.Get<0>(), Step, A.Middle(), B.Middle(), By, Lower));
			}
		}

		// The text input's editable text sits where the rule puts it, so the caret and the selection, drawn over its line, line up.
		for (const EPersonalUIInputKind Kind : {EPersonalUIInputKind::Single, EPersonalUIInputKind::Low})
		{
			const TSharedRef<SPersonalUITextInput> Input = SNew(SPersonalUITextInput).Kind(Kind).Text(H);
			Render(OnGround(Input), FIntPoint(Css(260.f), Css(60.f)));
			const FIntRect InputRect = RectOf(Input), EditRect = RectOf(Input->GetEditable());
			const int32 Height = Kind == EPersonalUIInputKind::Single ? PersonalUISizes::Px(ESize::ControlHeight, Step) : PersonalUISizes::Px(ESize::InputLowHeight, Step);
			const int32 Expected = SPersonalUITextInput::TextTopPx(Kind, Height, Step);
			TestEqual(FString::Printf(TEXT("text input%s at %d%%: the editable text's top (caret and selection line)"), Kind == EPersonalUIInputKind::Low ? TEXT(" low") : TEXT(""), Step),
				EditRect.Min.Y - InputRect.Min.Y, Expected);
		}
	}

	TArray<FString> Table;
	Table.Add(TEXT("Capitals' middle minus the middle of the box's inside measured on the drawn pixels, device px (HHHH): the drawn glyphs"));
	Table.Add(TEXT("measured, and in brackets the capitals over the drawn baseline at the font's cap height (0.66 em of the size Slate draws)"));
	Table.Add(TEXT(""));
	Table.Add(TEXT("| Piece | 80 | 100 | 120 | 140 | 160 |"));
	Table.Add(TEXT("|---|---|---|---|---|---|"));
	for (const FString& Name : Names)
	{
		Table.Add(FString::Printf(TEXT("| %s | %s |"), *Name, *FString::Join(Rows[Name], TEXT(" | "))));
	}
	Table.Add(TEXT(""));
	Table.Add(TEXT("The drawn inside's middle minus the layout box's inside middle (as prompt 1 took it) / the client's inside middle (from the bake)"));
	Table.Add(TEXT("minus the drawn inside's middle, device px:"));
	Table.Add(TEXT(""));
	Table.Add(TEXT("| Piece | 80 | 100 | 120 | 140 | 160 |"));
	Table.Add(TEXT("|---|---|---|---|---|---|"));
	for (const FString& Name : Names)
	{
		Table.Add(FString::Printf(TEXT("| %s | %s |"), *Name, *FString::Join(LayoutRows[Name], TEXT(" | "))));
	}
	Table.Add(TEXT(""));
	Table.Append(Detail);
	Table.Add(TEXT(""));
	Table.Append(RowLines);
	Table.Add(TEXT(""));
	Table.Append(Held);
	FFileHelper::SaveStringArrayToFile(Table, *(Out / TEXT("TextCentering_summary.txt")));
	for (const FString& Line : Table)
	{
		AddInfo(Line);
	}
	return true;
}

// The chain scrollbars at every step, standing and lying down, 300 css px long: the track is the baked tile repeated from the
// bar's start; every link has the same pixels (each pixel equals the one a link further on), with no seam at the tile's repeat.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChainScrollbarTest, "ACE.Personal.UI.ChainScrollbar",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChainScrollbarTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUITextCenteringTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): skipped."));
		return true;
	}
	FPersonalUIStyle::SetDataDirForTests(FString());
	ON_SCOPE_EXIT
	{
		PersonalUIScale::SetTestStep(0);
	};
	FString ManifestText;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("manifest.json read"), FFileHelper::LoadFileToString(ManifestText, *(FPersonalUIStyle::DataDir() / TEXT("Textures/manifest.json")))
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ManifestText), Manifest) && Manifest.IsValid()))
	{
		return false;
	}
	const FString Out = PictureDir();
	TArray<FString> Summary;
	Summary.Add(TEXT("step | bar | link px | tile px | links | track pixels compared | differing pixels"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		using PersonalUIScale::Units;
		for (const bool bHorizontal : {false, true})
		{
			const FString Name = bHorizontal ? TEXT("hscroll_chain_track_tile") : TEXT("scroll_chain_track_tile");
			const TSharedPtr<FJsonObject>* Pieces = nullptr;
			const TSharedPtr<FJsonObject>* Piece = nullptr;
			const TSharedPtr<FJsonObject>* Links = nullptr;
			int32 Link = 0;
			if (Manifest->TryGetObjectField(TEXT("pieces"), Pieces) && (*Pieces)->TryGetObjectField(Name, Piece) && (*Piece)->TryGetObjectField(TEXT("link_px"), Links))
			{
				// Plan 48: a tile is drawn from its set (the matching made step between the made steps).
				Link = int32((*Links)->GetNumberField(FString::FromInt(FPersonalUIStyle::Get().SetAt(FName(*Name), Step))));
			}
			if (!TestTrue(FString::Printf(TEXT("%s at %d%%: link_px in the manifest"), *Name, Step), Link > 0))
			{
				continue;
			}
			const FIntPoint Tile = FPersonalUIStyle::Get().SizePx(FName(*Name));
			const int32 Along = bHorizontal ? Tile.X : Tile.Y;
			TestEqual(FString::Printf(TEXT("%s at %d%%: the tile is 16 links long"), *Name, Step), Along, 16 * Link);

			// The handle at the far end, so the track shows from the start arrow to the handle.
			const int32 Length = PersonalUISizes::CssPx(300.f, Step);
			const int32 Thick = SPersonalUIScrollbar::ThicknessPx();
			const TSharedRef<SPersonalUIScrollbar> Bar = SNew(SPersonalUIScrollbar).bChain(true).bHorizontal(bHorizontal).ContentSize(1000.f).ViewSize(100.f).Offset(900.f);
			const TSharedRef<SWidget> Sized = SNew(SBox).WidthOverride(Units(bHorizontal ? Length : Thick)).HeightOverride(Units(bHorizontal ? Thick : Length))[Bar];
			const FIntPoint Canvas(bHorizontal ? Length + 40 : Thick + 40, bHorizontal ? Thick + 40 : Length + 40);
			const FPicture Picture = Render(OnGround(Sized), Canvas);
			SavePng(Out / FString::Printf(TEXT("Chain_%s_%d.png"), bHorizontal ? TEXT("lying") : TEXT("standing"), Step), Picture);
			const FIntRect R = RectOf(Bar);
			const FIntPoint Thumb = Bar->ThumbPx(Length - 2 * Thick);
			// From past the start arrow to before the handle, 3 css px clear of each for their shadows.
			const int32 Clear = PersonalUISizes::CssPx(3.f, Step);
			const int32 From = Thick + Clear;
			const int32 To = Thick + Thumb.X - Clear;
			int32 Compared = 0, Differing = 0;
			for (int32 P = From; P + Link < To; ++P)
			{
				for (int32 T = 0; T < Thick; ++T)
				{
					const FIntPoint A = bHorizontal ? FIntPoint(R.Min.X + P, R.Min.Y + T) : FIntPoint(R.Min.X + T, R.Min.Y + P);
					const FIntPoint B = bHorizontal ? A + FIntPoint(Link, 0) : A + FIntPoint(0, Link);
					if (A.X < 0 || A.Y < 0 || B.X >= Picture.W || B.Y >= Picture.H)
					{
						continue;
					}
					const FColor CA = Picture.At(A.X, A.Y), CB = Picture.At(B.X, B.Y);
					++Compared;
					if (FMath::Max3(FMath::Abs(CA.R - CB.R), FMath::Abs(CA.G - CB.G), FMath::Abs(CA.B - CB.B)) > 1)
					{
						++Differing;
					}
				}
			}
			const int32 Seen = (To - From) / Link;
			TestTrue(FString::Printf(TEXT("%s at %d%%: %d links in view, more than one tile"), *Name, Step, Seen), To - From > Along + Link);
			TestEqual(FString::Printf(TEXT("%s at %d%%: every link the same (pixels differing from the next link)"), *Name, Step), Differing, 0);
			Summary.Add(FString::Printf(TEXT("%d | %s | %d | %d | %d | %d | %d"), Step, bHorizontal ? TEXT("lying") : TEXT("standing"), Link, Along, Seen, Compared, Differing));
		}
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Chain_summary.txt")));
	for (const FString& Line : Summary)
	{
		AddInfo(Line);
	}
	return true;
}

#endif
