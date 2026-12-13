#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "Brushes/SlateColorBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Input/Events.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEInputBindings.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUILayoutResolver.h"
#include "UI/ACEUIResourceResolver.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIFrameTest.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Tests/Personal/PersonalUIGroundCheck.h"

namespace PersonalUIMenuWindowTests
{
	using PersonalUISizes::ESize;

	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	FString RectText(const FIntRect& R)
	{
		return FString::Printf(TEXT("(%d,%d %dx%d)"), R.Min.X, R.Min.Y, R.Width(), R.Height());
	}

	/** The window save file and the menu's test state of the test, never the developer's. */
	struct FMenuFixture
	{
		FString Path;
		explicit FMenuFixture(const TCHAR* Name)
		{
			Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIMenu") / Name;
			IFileManager::Get().Delete(*Path, false, true, true);
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::SetSavePathForTests(Path);
			PersonalUIMenu::RegisterKeys();
		}
		~FMenuFixture()
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIMenu::SetShiftForTests(TOptional<bool>());
			PersonalUIMenu::SetTestLabelForTests(FString());
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
			FPersonalNewInterface::SetActive(false);
		}
	};

	/** A fresh desk at a step on a screen in css px, every window closed and the menu ids forgotten. */
	FIntPoint FreshDesk(int32 Step, FVector2D ScreenCss = FVector2D(1600.0, 1000.0))
	{
		PersonalUIScale::SetTestStep(Step);
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::CloseAll();
		for (int32 N = 1; N <= 6; ++N)
		{
			PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
		}
		// After-merge build 1: the pages' kept heights too.
		PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
		PersonalUIWindows::Forget(PersonalUIMenu::ConfigPageId);
		for (const FPersonalUIWindowSpec& Each : PersonalUIFrameTest::Specs())
		{
			PersonalUIWindows::Forget(Each.Id);
		}
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.Options = FPersonalUIDeskOptions();
		const FIntPoint Screen(Css(float(ScreenCss.X), Step), Css(float(ScreenCss.Y), Step));
		D.SetScreen(Screen, Step);
		return Screen;
	}

	int32 Section(const TCHAR* Name) { return PersonalUIMenu::FindSection(Name); }
	int32 Page(const TCHAR* SectionName, const TCHAR* Name) { return PersonalUIMenu::FindPage(Section(SectionName), Name); }
	/** A window shows a section on a page (null: the section has no pages). */
	bool Shows(const FString& Id, const TCHAR* SectionName, const TCHAR* PageName)
	{
		return PersonalUIMenu::SectionOf(Id) == Section(SectionName) && PersonalUIMenu::PageOf(Id) == (PageName ? Page(SectionName, PageName) : INDEX_NONE);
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

	FIntPoint Middle(const FIntRect& R)
	{
		return R.Min + R.Size() / 2;
	}

	// --- Hit testing as Slate does it (no renderer needed), as in the stage C tests ------------------------------------------

	struct FHitScene
	{
		TSharedRef<SVirtualWindow> Window;
		FHittestGrid Grid;
		FIntPoint Size;
		TOptional<FWidgetAndPointer> LastHandler;

		FHitScene(const TSharedRef<SWidget>& Content, FIntPoint InSize)
			: Window(SNew(SVirtualWindow).Size(FVector2D(InSize)))
			, Size(InSize)
		{
			Window->SetContent(Content);
		}

		void Paint()
		{
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				++GFrameCounter;
				Window->SlatePrepass(1.f);
				const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(Size), FSlateLayoutTransform());
				Grid.SetHittestArea(FVector2D::ZeroVector, FVector2D(Size));
				Grid.Clear();
				FSlateWindowElementList Elements(Window);
				const FPaintArgs Args(nullptr, Grid, FVector2D::ZeroVector, FApp::GetCurrentTime(), 0.f);
				Window->Paint(Args, Geometry, Geometry.GetLayoutBoundingRect(), Elements, 0, FWidgetStyle(), true);
			}
		}

		TArray<FWidgetAndPointer> PathAt(FIntPoint P)
		{
			return Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false);
		}

		/** The frame window a point hits (its id), or empty. */
		FString WindowAt(FIntPoint P)
		{
			const TArray<FWidgetAndPointer> Path = PathAt(P);
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				if (Path[I].Widget->GetTag() == SPersonalUIFrameWindow::WindowTag)
				{
					return StaticCastSharedRef<SPersonalUIFrameWindow>(Path[I].Widget)->GetId();
				}
			}
			return FString();
		}

		/** The point is over a new-interface piece (a visible blocker on the path): no world hover or click there. */
		bool IsOverPiece(FIntPoint P)
		{
			for (const FWidgetAndPointer& Each : PathAt(P))
			{
				if (Each.Widget->GetTag() == PersonalUIHit::BlockerTag && Each.Widget->GetVisibility() == EVisibility::Visible)
				{
					return true;
				}
			}
			return false;
		}

		static FPointerEvent Event(FIntPoint P, FKey Button)
		{
			const FVector2D At = FVector2D(P) + FVector2D(0.5, 0.5);
			TSet<FKey> Pressed;
			if (Button.IsValid())
			{
				Pressed.Add(Button);
			}
			return FPointerEvent(0, At, At, Pressed, Button, 0.f, FModifierKeysState());
		}

		static bool IsWindowWidget(const SWidget& Widget)
		{
			return Widget.GetType() == FName(TEXT("SVirtualWindow")) || Widget.GetType() == FName(TEXT("SWindow"));
		}

		/** A left press routed as Slate routes it (preview down, press up). Returns the widget that took it. */
		TSharedPtr<SWidget> Press(FIntPoint P)
		{
			Paint();
			const TArray<FWidgetAndPointer> Path = PathAt(P);
			const FPointerEvent Down = Event(P, EKeys::LeftMouseButton);
			for (const FWidgetAndPointer& Each : Path)
			{
				if (!IsWindowWidget(Each.Widget.Get()) && Each.Widget->OnPreviewMouseButtonDown(Each.Geometry, Down).IsEventHandled())
				{
					break;
				}
			}
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				if (!IsWindowWidget(Path[I].Widget.Get()) && Path[I].Widget->OnMouseButtonDown(Path[I].Geometry, Down).IsEventHandled())
				{
					LastHandler = Path[I];
					return Path[I].Widget;
				}
			}
			LastHandler.Reset();
			return nullptr;
		}

		void Release(FIntPoint P)
		{
			if (LastHandler.IsSet())
			{
				const FWidgetAndPointer Handler = LastHandler.GetValue();
				LastHandler.Reset();
				Handler.Widget->OnMouseButtonUp(Handler.Geometry, Event(P, EKeys::LeftMouseButton));
			}
		}

		/** A whole click: press and release at the same point. */
		TSharedPtr<SWidget> Click(FIntPoint P)
		{
			const TSharedPtr<SWidget> Took = Press(P);
			Release(P);
			Paint();
			return Took;
		}

		EMouseCursor::Type CursorAt(FIntPoint P)
		{
			const TArray<FWidgetAndPointer> Path = PathAt(P);
			const FPointerEvent Move = Event(P, EKeys::Invalid);
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				const FCursorReply Reply = Path[I].Widget->OnCursorQuery(Path[I].Geometry, Move);
				if (Reply.IsEventHandled())
				{
					return Reply.GetCursorType();
				}
			}
			return EMouseCursor::Default;
		}
	};

	TSharedRef<SWidget> DeskRoot()
	{
		return SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()];
	}

	// --- Pictures ---------------------------------------------------------------------------------------------------------

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[FMath::Clamp(Y, 0, H - 1) * W + FMath::Clamp(X, 0, W - 1)]; }
		float Luma(int32 X, int32 Y) const { const FColor C = At(X, Y); return 0.299f * C.R + 0.587f * C.G + 0.114f * C.B; }
	};

	FString ThemeDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUITheme="), Dir) ? Dir : FString();
	}

	FString PictureDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUIPictures="), Dir) ? Dir : FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI");
	}

	bool LoadPng(const FString& Path, FPicture& Out)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent))
		{
			return false;
		}
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> Decoder = Module.CreateImageWrapper(EImageFormat::PNG);
		TArray64<uint8> Raw;
		if (!Decoder || !Decoder->SetCompressed(Bytes.GetData(), Bytes.Num()) || !Decoder->GetRaw(ERGBFormat::BGRA, 8, Raw))
		{
			return false;
		}
		Out.W = int32(Decoder->GetWidth());
		Out.H = int32(Decoder->GetHeight());
		Out.Pixels.SetNumUninitialized(Out.W * Out.H);
		FMemory::Memcpy(Out.Pixels.GetData(), Raw.GetData(), Raw.Num());
		return true;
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

	FPicture Render(const TSharedRef<SWidget>& Content, FIntPoint Size)
	{
		FPicture Out;
		FWidgetRenderer Renderer(true, true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(FVector2D(Size), TF_Bilinear, false);
		const TSharedRef<SWidget> Root = SNew(SDPIScaler).DPIScale(1.f)[Content];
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

	FPicture Crop(const FPicture& P, const FIntRect& R)
	{
		FPicture Out;
		Out.W = R.Width();
		Out.H = R.Height();
		Out.Pixels.Init(FColor::Black, Out.W * Out.H);
		for (int32 Y = 0; Y < Out.H; ++Y)
		{
			for (int32 X = 0; X < Out.W; ++X)
			{
				const int32 SX = R.Min.X + X, SY = R.Min.Y + Y;
				if (SX >= 0 && SY >= 0 && SX < P.W && SY < P.H)
				{
					Out.Pixels[Y * Out.W + X] = P.At(SX, SY);
				}
			}
		}
		return Out;
	}

	/** Reference left, client right. */
	FPicture Pair(const FPicture& Reference, const FPicture& Client)
	{
		FPicture Out;
		const int32 Gap = 16;
		Out.W = Reference.W + Gap + Client.W;
		Out.H = FMath::Max(Reference.H, Client.H);
		Out.Pixels.Init(FColor(16, 16, 18, 255), Out.W * Out.H);
		for (int32 Y = 0; Y < Reference.H; ++Y) for (int32 X = 0; X < Reference.W; ++X) Out.Pixels[Y * Out.W + X] = Reference.At(X, Y);
		for (int32 Y = 0; Y < Client.H; ++Y) for (int32 X = 0; X < Client.W; ++X) Out.Pixels[Y * Out.W + Reference.W + Gap + X] = Client.At(X, Y);
		return Out;
	}

	const FSlateColorBrush& Ground()
	{
		static const FSlateColorBrush Brush(FLinearColor(FColor(0x30, 0x30, 0x34)));
		return Brush;
	}

	struct FRefRect
	{
		double X = 0, Y = 0, W = 0, H = 0;
	};

	/**
	 * The pinned main menu window's strip between the page and the line (2026-11-26): Side pixels at the page's left, right and
	 * under it. Under the page it is black; at the left and right each row has the fade of the page's row beside it.
	 */
	struct FStrip
	{
		/** Under the page, corners included: the largest channel value and the mean of all channels. */
		int32 BottomMax = 0;
		double BottomMean = 0.0;
		/** Left (0) and right (1): over every row of the page, the strip's mean less the mean of the page's Side pixels beside it. */
		double SideBias[2] = {0.0, 0.0};
		/** The rows where the page beside the strip is black (its mean at most 1 level), and how many of them are not black in the strip (mean over 2). */
		int32 BlackRows[2] = {0, 0};
		int32 BlackRowsOff[2] = {0, 0};

		FString ToString() const
		{
			return FString::Printf(TEXT("under the page: largest %d, mean %.2f; left: strip less page %+.2f, black rows off %d of %d; right: strip less page %+.2f, black rows off %d of %d"),
				BottomMax, BottomMean, SideBias[0], BlackRowsOff[0], BlackRows[0], SideBias[1], BlackRowsOff[1], BlackRows[1]);
		}
	};

	FStrip MeasureStrip(const FPicture& P, const FIntRect& Page, int32 Side)
	{
		FStrip Out;
		auto Level = [&P](int32 X, int32 Y) { const FColor C = P.At(X, Y); return (C.R + C.G + C.B) / 3.0; };
		double Sum = 0.0;
		int32 Count = 0;
		for (int32 Y = Page.Max.Y; Y < Page.Max.Y + Side; ++Y)
		{
			for (int32 X = Page.Min.X - Side; X < Page.Max.X + Side; ++X)
			{
				const FColor C = P.At(X, Y);
				Out.BottomMax = FMath::Max(Out.BottomMax, int32(FMath::Max3(C.R, C.G, C.B)));
				Sum += Level(X, Y);
				++Count;
			}
		}
		Out.BottomMean = Count ? Sum / Count : 0.0;
		for (int32 S = 0; S < 2; ++S)
		{
			const int32 StripX = S == 0 ? Page.Min.X - Side : Page.Max.X;
			const int32 PageX = S == 0 ? Page.Min.X : Page.Max.X - Side;
			double Bias = 0.0;
			for (int32 Y = Page.Min.Y; Y < Page.Max.Y; ++Y)
			{
				double Strip = 0.0, Beside = 0.0;
				for (int32 I = 0; I < Side; ++I)
				{
					Strip += Level(StripX + I, Y);
					Beside += Level(PageX + I, Y);
				}
				Strip /= FMath::Max(1, Side);
				Beside /= FMath::Max(1, Side);
				Bias += Strip - Beside;
				if (Beside <= 1.0)
				{
					++Out.BlackRows[S];
					Out.BlackRowsOff[S] += Strip > 2.0 ? 1 : 0;
				}
			}
			Out.SideBias[S] = Bias / FMath::Max(1, Page.Height());
		}
		return Out;
	}

	TArray<FRefRect> RefRects(const TSharedPtr<FJsonObject>& Picture, const TCHAR* Key)
	{
		TArray<FRefRect> Out;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Picture || !Picture->TryGetArrayField(Key, Values))
		{
			return Out;
		}
		// A single rectangle is four numbers; a list is a list of four-number lists.
		if (Values->Num() == 4 && (*Values)[0]->Type == EJson::Number)
		{
			Out.Add({(*Values)[0]->AsNumber(), (*Values)[1]->AsNumber(), (*Values)[2]->AsNumber(), (*Values)[3]->AsNumber()});
			return Out;
		}
		for (const TSharedPtr<FJsonValue>& Each : *Values)
		{
			const TArray<TSharedPtr<FJsonValue>>& R = Each->AsArray();
			if (R.Num() == 4)
			{
				Out.Add({R[0]->AsNumber(), R[1]->AsNumber(), R[2]->AsNumber(), R[3]->AsNumber()});
			}
		}
		return Out;
	}

	/**
	 * The capitals of a light one-line text (HHHH) in Area, from the drawn glyphs, cap top to baseline (stage B's measure,
	 * PersonalUITextCenteringTests): on each of the H's stem columns, the first fully covered row less the covered part of the
	 * rows above it, and the baseline under the last row the glyph covers at least half. Averaged over the stem columns.
	 */
	struct FCaps
	{
		bool bFound = false;
		double Top = 0.0;
		double Bottom = 0.0;
		int32 Columns = 0;
		double Middle() const { return (Top + Bottom) / 2.0; }
	};

	FCaps MeasureCaps(const FPicture& P, const FIntRect& Area)
	{
		FCaps Caps;
		const int32 X0 = FMath::Max(0, Area.Min.X), X1 = FMath::Min(P.W, Area.Max.X);
		const int32 Y0 = FMath::Max(0, Area.Min.Y), Y1 = FMath::Min(P.H, Area.Max.Y);
		if (X1 - X0 < 8 || Y1 - Y0 < 4)
		{
			return Caps;
		}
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
		auto GroundAt = [&](int32 Y)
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
				const float D = P.Luma(X, Y) - GroundAt(Y);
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
			int32 RunA = -1, RunB = -2;
			for (int32 Y = MinY; Y <= MaxY; ++Y)
			{
				if (P.Luma(X, Y) - GroundAt(Y) <= 60.f)
				{
					continue;
				}
				int32 E = Y;
				while (E + 1 <= MaxY && P.Luma(X, E + 1) - GroundAt(E + 1) > 60.f)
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
			int32 TopA = RunA, BotB = RunB;
			while (TopA - 1 >= Y0 && P.Luma(X, TopA - 1) - GroundAt(TopA - 1) > 3.f)
			{
				--TopA;
			}
			while (BotB + 1 < Y1 && P.Luma(X, BotB + 1) - GroundAt(BotB + 1) > 3.f)
			{
				++BotB;
			}
			auto Darkening = [&](int32 Y) { const float G = GroundAt(Y); return G > 1.f ? FMath::Clamp(1.f - P.Luma(X, Y) / G, 0.f, 1.f) : 0.f; };
			double Top = 0.0;
			{
				int32 Y = TopA;
				double Partial = 0.0;
				for (; Y <= BotB; ++Y)
				{
					const double A = Cover(P.Luma(X, Y), I, GroundAt(Y), Y == TopA ? Darkening(Y - 1) : 0.f);
					if (A >= 0.95)
					{
						break;
					}
					Partial += A;
				}
				Top = Y - Partial;
			}
			double Bottom = 0.0;
			for (int32 Y = BotB; Y >= TopA; --Y)
			{
				if (Cover(P.Luma(X, Y), I, GroundAt(Y), Y == BotB ? Darkening(Y + 1) : 0.f) >= 0.5)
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
}

// ---------------------------------------------------------------------------------------------------------------------------

// Each section and page, the labels and their order, each section's key page; the window's size and rows at every step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowSectionsTest, "ACE.Personal.UI.MenuWindow.Sections",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowSectionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	FMenuFixture Fixture(TEXT("Sections.json"));
	struct FExpected
	{
		const TCHAR* Section;
		TArray<const TCHAR*> Pages;
		/** The page the section's key opens (gvbz, 2026-11-26); null for Backpack. */
		const TCHAR* KeyPage;
	};
	const FExpected Expected[] = {
		{TEXT("Backpack"), {}, nullptr},
		{TEXT("Community"), {TEXT("Allegiance"), TEXT("Fellowship"), TEXT("Friends"), TEXT("Squelch")}, TEXT("Fellowship")},
		{TEXT("Spells"), {TEXT("Spellbook"), TEXT("Components")}, TEXT("Spellbook")},
		{TEXT("Character"), {TEXT("Attributes"), TEXT("Skills"), TEXT("Titles"), TEXT("Information"), TEXT("Cantrips"), TEXT("Luminance")}, TEXT("Skills")},
		{TEXT("Quests"), {TEXT("Contracts"), TEXT("Journal"), TEXT("Books")}, TEXT("Contracts")},
		{TEXT("World"), {TEXT("Map"), TEXT("Atlas"), TEXT("House")}, TEXT("Map")},
		{TEXT("Settings"), {TEXT("Game Play"), TEXT("Character"), TEXT("Chat"), TEXT("Config"), TEXT("Keybinds")}, TEXT("Game Play")},
	};
	const TConstArrayView<PersonalUIMenu::FSection> Sections = PersonalUIMenu::Sections();
	if (!TestEqual(TEXT("Seven sections"), Sections.Num(), int32(UE_ARRAY_COUNT(Expected))))
	{
		return false;
	}
	for (int32 S = 0; S < Sections.Num(); ++S)
	{
		TestEqual(FString::Printf(TEXT("Section %d"), S + 1), FString(Sections[S].Name), FString(Expected[S].Section));
		TestEqual(FString::Printf(TEXT("%s: number of pages"), Expected[S].Section), Sections[S].Pages.Num(), Expected[S].Pages.Num());
		for (int32 P = 0; P < FMath::Min(Sections[S].Pages.Num(), Expected[S].Pages.Num()); ++P)
		{
			TestEqual(FString::Printf(TEXT("%s: page %d"), Expected[S].Section, P + 1), FString(Sections[S].Pages[P]), FString(Expected[S].Pages[P]));
		}
		TestEqual(FString::Printf(TEXT("%s: the key page"), Expected[S].Section), PersonalUIMenu::PageName(S, PersonalUIMenu::KeyPage(S)), FString(Expected[S].KeyPage ? Expected[S].KeyPage : TEXT("")));
		TestEqual(FString::Printf(TEXT("%s: a key page only with pages"), Expected[S].Section), PersonalUIMenu::KeyPage(S) != INDEX_NONE, Expected[S].Pages.Num() > 0);
	}
	TestEqual(TEXT("Find by name ignoring case and spaces"), PersonalUIMenu::FindPage(Section(TEXT("settings")), TEXT("gameplay")), 0);
	TestEqual(TEXT("No such section"), PersonalUIMenu::FindSection(TEXT("Journal")), INDEX_NONE);

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		FreshDesk(Step);
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		TestEqual(FString::Printf(TEXT("%d%%: section row 42 css px (8 + the tab)"), Step), PersonalUIMenu::SectionRowPx(Step), Css(8.f, Step) + PersonalUISizes::Px(ESize::TabHeightB2, Step));
		TestEqual(FString::Printf(TEXT("%d%%: page row 36 css px (2 + the tab)"), Step), PersonalUIMenu::PageRowPx(Step), Css(2.f, Step) + PersonalUISizes::Px(ESize::TabHeightB2, Step));
		for (int32 S = 0; S < Sections.Num(); ++S)
		{
			const FString Id = PersonalUIMenu::OpenNew(S, INDEX_NONE, FString(), TEXT("test"));
			const FString Where = FString::Printf(TEXT("%d%% %s"), Step, Sections[S].Name);
			TestEqual(Where + TEXT(": opened on the section's key page"), PersonalUIMenu::PageOf(Id), PersonalUIMenu::KeyPage(S));
			// 880 by 700 css px at every section: the inside 872 by 692 and the thin frame (2026-11-28; was 868 by 688 and the full
			// frame). In whole pixels: the inside and the frame each rounded, so 1 px off the card's fractions at 140% and 160%.
			const FIntRect R = D.Rect(Id);
			TestEqual(Where + TEXT(": the thin frame"), D.FramePx(Id), PersonalUISizes::Px(ESize::FrameThin, Step));
			TestEqual(Where + TEXT(": width"), R.Width(), Css(872.f, Step) + 2 * PersonalUISizes::Px(ESize::FrameThin, Step));
			TestEqual(Where + TEXT(": height"), R.Height(), Css(692.f, Step) + 2 * PersonalUISizes::Px(ESize::FrameThin, Step));
			TestTrue(Where + TEXT(": the outer size within a pixel of 880 by 700 css px"), FMath::Abs(R.Width() - 880.0 * Step / 100.0) <= 1.0 && FMath::Abs(R.Height() - 700.0 * Step / 100.0) <= 1.0);
			TestEqual(Where + TEXT(": no title bar"), D.TitlePx(Id), 0);
			TestEqual(Where + TEXT(": the page starts under the rows"), D.BodyTopPx(Id), PersonalUIMenu::RowsPx(S, Step));
			const TSharedPtr<SPersonalUIMenuWindow> Widget = PersonalUIMenu::FindWidget(Id);
			if (!TestTrue(Where + TEXT(": the window's inside"), Widget.IsValid()))
			{
				continue;
			}
			// The tabs: seven sections, each as wide as its own label; the page tabs of the section.
			const TArray<TSharedPtr<SPersonalUITab>>& Tabs = Widget->GetSectionTabs()->GetTabs();
			TestEqual(Where + TEXT(": seven section tabs"), Tabs.Num(), Sections.Num());
			TestEqual(Where + TEXT(": the section tab selected"), Widget->GetSectionTabs()->GetSelected(), S);
			if (Sections[S].Pages.Num())
			{
				TestTrue(Where + TEXT(": page tabs"), Widget->GetPageTabs().IsValid() && Widget->GetPageTabs()->GetTabs().Num() == Sections[S].Pages.Num());
				TestEqual(Where + TEXT(": the key page's tab selected"), Widget->GetPageTabs() ? Widget->GetPageTabs()->GetSelected() : -1, PersonalUIMenu::KeyPage(S));
			}
			else
			{
				TestFalse(Where + TEXT(": no page tabs"), Widget->GetPageTabs().IsValid());
			}
			PersonalUIMenu::Close(Id, TEXT("test"));
		}
	}
	return true;
}

// Plain click, Shift and click on section tabs and page tabs (a new window, its place), the selected tab, and never two windows on
// the same section and page, through the real widgets.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowClicksTest, "ACE.Personal.UI.MenuWindow.Clicks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowClicksTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	FMenuFixture Fixture(TEXT("Clicks.json"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FIntPoint Screen = FreshDesk(Step);
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		FHitScene Scene(DeskRoot(), Screen);
		const FString Where = FString::Printf(TEXT("%d%%"), Step);
		const FString A = PersonalUIMenu::OpenNew(Section(TEXT("Community")), INDEX_NONE, FString(), TEXT("test"));
		TestEqual(Where + TEXT(": the first window is Menu1"), A, FString(TEXT("Menu1")));
		TestTrue(Where + TEXT(": opened on Community's key page, Fellowship"), Shows(A, TEXT("Community"), TEXT("Fellowship")));
		Scene.Paint();
		auto SectionTab = [](const FString& Id, const TCHAR* Name) -> TSharedPtr<SPersonalUITab>
		{
			const TSharedPtr<SPersonalUIMenuWindow> W = PersonalUIMenu::FindWidget(Id);
			return W ? W->GetSectionTabs()->GetTabs()[Section(Name)] : nullptr;
		};
		auto PageTab = [](const FString& Id, const TCHAR* SectionName, const TCHAR* PageName) -> TSharedPtr<SPersonalUITab>
		{
			const TSharedPtr<SPersonalUIMenuWindow> W = PersonalUIMenu::FindWidget(Id);
			const int32 Index = Page(SectionName, PageName);
			return W && W->GetPageTabs() && W->GetPageTabs()->GetTabs().IsValidIndex(Index) ? W->GetPageTabs()->GetTabs()[Index] : nullptr;
		};
		// A click on a tab of a window. The window is brought to the front first, so no other window covers the tab (a press on
		// it would bring it to the front anyway).
		auto ClickTab = [&Scene](const FString& Id, const TSharedPtr<SPersonalUITab>& Tab, bool bShift)
		{
			PersonalUIWindows::Raise(Id);
			Scene.Paint();
			PersonalUIMenu::SetShiftForTests(bShift);
			Scene.Click(Middle(RectOf(Tab)));
			PersonalUIMenu::SetShiftForTests(false);
		};

		// A plain click on a section tab changes that window's section: the first time to the section's key page.
		ClickTab(A, SectionTab(A, TEXT("Spells")), false);
		TestTrue(Where + TEXT(": a click on Spells shows Spells, Spellbook"), Shows(A, TEXT("Spells"), TEXT("Spellbook")));
		TestEqual(Where + TEXT(": in the same window"), PersonalUIMenu::OpenWindows().Num(), 1);
		// A page tab changes the page in its window.
		ClickTab(A, PageTab(A, TEXT("Spells"), TEXT("Components")), false);
		TestTrue(Where + TEXT(": a click on Components"), Shows(A, TEXT("Spells"), TEXT("Components")));
		// The page is remembered per section while the window is open.
		ClickTab(A, SectionTab(A, TEXT("Backpack")), false);
		TestTrue(Where + TEXT(": Backpack, which has no page"), Shows(A, TEXT("Backpack"), nullptr));
		TestFalse(Where + TEXT(": Backpack shows no page row"), PersonalUIMenu::FindWidget(A)->GetPageTabs().IsValid());
		ClickTab(A, SectionTab(A, TEXT("Spells")), false);
		TestTrue(Where + TEXT(": back on Spells, the page last shown there (Components)"), Shows(A, TEXT("Spells"), TEXT("Components")));
		// A section shown for the first time opens on its key page, which is not always its first page.
		ClickTab(A, SectionTab(A, TEXT("Character")), false);
		TestTrue(Where + TEXT(": Character the first time: Skills, its key page"), Shows(A, TEXT("Character"), TEXT("Skills")));
		ClickTab(A, SectionTab(A, TEXT("Spells")), false);
		TestTrue(Where + TEXT(": and Spells again on Components"), Shows(A, TEXT("Spells"), TEXT("Components")));

		// Shift and click on a section tab that is not selected: another window on that section's key page, 24 css px right and
		// down from this one, in front.
		const FIntRect RectA = D.Rect(A);
		ClickTab(A, SectionTab(A, TEXT("Character")), true);
		TArray<FString> Open = PersonalUIMenu::OpenWindows();
		if (!TestEqual(Where + TEXT(": Shift and click on a section tab opens another window"), Open.Num(), 2))
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			continue;
		}
		const FString B = Open.Last();
		TestEqual(Where + TEXT(": Menu2, in front"), B, FString(TEXT("Menu2")));
		TestTrue(Where + TEXT(": the new window shows Character on its key page, Skills"), Shows(B, TEXT("Character"), TEXT("Skills")));
		TestTrue(Where + TEXT(": the first window keeps Spells, Components"), Shows(A, TEXT("Spells"), TEXT("Components")));
		TestTrue(Where + FString::Printf(TEXT(": 24 css px right and down (%s from %s)"), *RectText(D.Rect(B)), *RectText(RectA)),
			D.Rect(B).Min == RectA.Min + FIntPoint(Css(24.f, Step), Css(24.f, Step)));
		// A page tab of the second window changes only its own page.
		ClickTab(B, PageTab(B, TEXT("Character"), TEXT("Titles")), false);
		TestTrue(Where + TEXT(": the second window on Titles"), Shows(B, TEXT("Character"), TEXT("Titles")));
		TestTrue(Where + TEXT(": the first window still on Spells, Components"), Shows(A, TEXT("Spells"), TEXT("Components")));

		// Shift and click on a page tab that is not selected: another window on that section and page.
		const FIntRect RectB = D.Rect(B);
		ClickTab(B, PageTab(B, TEXT("Character"), TEXT("Attributes")), true);
		Open = PersonalUIMenu::OpenWindows();
		if (!TestEqual(Where + TEXT(": Shift and click on a page tab opens another window"), Open.Num(), 3))
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			continue;
		}
		const FString C = Open.Last();
		TestEqual(Where + TEXT(": Menu3, in front"), C, FString(TEXT("Menu3")));
		TestTrue(Where + TEXT(": Menu3 shows Character, Attributes"), Shows(C, TEXT("Character"), TEXT("Attributes")));
		TestTrue(Where + TEXT(": Menu2 stays on Character, Titles"), Shows(B, TEXT("Character"), TEXT("Titles")));
		TestTrue(Where + TEXT(": Menu3 24 css px right and down from Menu2"), D.Rect(C).Min == RectB.Min + FIntPoint(Css(24.f, Step), Css(24.f, Step)));

		// Shift and click on the selected tab does nothing, on a section tab or a page tab.
		ClickTab(C, SectionTab(C, TEXT("Character")), true);
		ClickTab(C, PageTab(C, TEXT("Character"), TEXT("Attributes")), true);
		TestEqual(Where + TEXT(": Shift and click on the selected tabs opens nothing"), PersonalUIMenu::OpenWindows().Num(), 3);
		PersonalUIMenu::OnSectionTab(C, Section(TEXT("Character")), true);
		PersonalUIMenu::OnPageTab(C, Page(TEXT("Character"), TEXT("Attributes")), true);
		TestEqual(Where + TEXT(": nor through the menu's own calls"), PersonalUIMenu::OpenWindows().Num(), 3);
		TestTrue(Where + TEXT(": Menu3 is as it was"), Shows(C, TEXT("Character"), TEXT("Attributes")) && PersonalUIMenu::FrontWindow() == C);

		// Never two windows on the same section and page. Menu2 back on Character, Skills (no window shows that now).
		ClickTab(B, PageTab(B, TEXT("Character"), TEXT("Skills")), false);
		TestTrue(Where + TEXT(": Menu2 on Character, Skills"), Shows(B, TEXT("Character"), TEXT("Skills")));
		// Shift and click on a section tab whose key page another window shows: that window comes to the front, nothing opens.
		ClickTab(A, SectionTab(A, TEXT("Character")), true);
		TestEqual(Where + TEXT(": Shift and click on Character while Menu2 shows Character, Skills: no new window"), PersonalUIMenu::OpenWindows().Num(), 3);
		TestEqual(Where + TEXT(": Menu2 comes to the front instead"), PersonalUIMenu::FrontWindow(), B);
		TestTrue(Where + TEXT(": the window clicked stays as it was"), Shows(A, TEXT("Spells"), TEXT("Components")));
		// A plain click on a section tab, the same: Menu1 last showed Skills in Character.
		ClickTab(A, SectionTab(A, TEXT("Character")), false);
		TestEqual(Where + TEXT(": a plain click on Character: Menu2 comes to the front"), PersonalUIMenu::FrontWindow(), B);
		TestTrue(Where + TEXT(": Menu1 stays on Spells, Components"), Shows(A, TEXT("Spells"), TEXT("Components")));
		// A plain click on a page tab whose page another window shows (Menu3 shows Character, Attributes).
		ClickTab(B, PageTab(B, TEXT("Character"), TEXT("Attributes")), false);
		TestEqual(Where + TEXT(": a plain click on Attributes in Menu2: Menu3 comes to the front"), PersonalUIMenu::FrontWindow(), C);
		TestTrue(Where + TEXT(": Menu2 stays on Skills"), Shows(B, TEXT("Character"), TEXT("Skills")));
		// Shift and click on that page tab, the same.
		ClickTab(B, PageTab(B, TEXT("Character"), TEXT("Attributes")), true);
		TestEqual(Where + TEXT(": Shift and click on Attributes in Menu2: Menu3 comes to the front"), PersonalUIMenu::FrontWindow(), C);
		TestEqual(Where + TEXT(": and no window opens"), PersonalUIMenu::OpenWindows().Num(), 3);
		TestTrue(Where + TEXT(": Menu2 still on Skills"), Shows(B, TEXT("Character"), TEXT("Skills")));
		// A page no window shows is free as before.
		ClickTab(B, PageTab(B, TEXT("Character"), TEXT("Information")), false);
		TestTrue(Where + TEXT(": Menu2 on Information"), Shows(B, TEXT("Character"), TEXT("Information")));
		{
			// No two open windows show the same section and page.
			TSet<FString> Shown;
			for (const FString& Id : PersonalUIMenu::OpenWindows())
			{
				bool bAlready = false;
				Shown.Add(FString::Printf(TEXT("%d.%d"), PersonalUIMenu::SectionOf(Id), PersonalUIMenu::PageOf(Id)), &bAlready);
				TestFalse(Where + TEXT(": ") + PersonalUIMenu::Describe(Id) + TEXT(" is shown once only"), bAlready);
			}
		}

		// Near the screen's bottom right the new window is kept on screen.
		D.MoveTo(B, Screen - D.Rect(B).Size());
		ClickTab(B, SectionTab(B, TEXT("World")), true);
		const FString E = PersonalUIMenu::FrontWindow();
		TestEqual(Where + TEXT(": a fourth window, Menu4"), E, FString(TEXT("Menu4")));
		TestTrue(Where + TEXT(": kept on screen"), D.Rect(E).Max.X <= Screen.X && D.Rect(E).Max.Y <= Screen.Y);
		TestTrue(Where + TEXT(": Menu4 shows World, Map"), Shows(E, TEXT("World"), TEXT("Map")));

		// Close (×) closes only its own window; the next new window takes the first free id.
		PersonalUIWindows::Raise(A);
		Scene.Paint();
		Scene.Click(Middle(RectOf(PersonalUIMenu::FindWidget(A)->GetCloseButton())));
		TestFalse(Where + TEXT(": × closes Menu1"), PersonalUIMenu::IsOpen(A));
		TestEqual(Where + TEXT(": the others stay"), PersonalUIMenu::OpenWindows().Num(), 3);
		TestEqual(Where + TEXT(": the next window is Menu1 again"), PersonalUIMenu::OpenNew(Section(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test")), FString(TEXT("Menu1")));
		// Opening what a window shows already opens nothing: that window comes to the front.
		TestEqual(Where + TEXT(": opening World, Map again gives Menu4"), PersonalUIMenu::OpenNew(Section(TEXT("World")), INDEX_NONE, FString(), TEXT("test")), E);
		TestEqual(Where + TEXT(": still four windows"), PersonalUIMenu::OpenWindows().Num(), 4);
		PersonalUIMenu::CloseAll(TEXT("test"));
	}
	return true;
}

// The section key rule in every case, each section's key page, no Books key, and no two windows on the same section and page;
// Compass opens nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowSectionKeysTest, "ACE.Personal.UI.MenuWindow.SectionKeys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowSectionKeysTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	FMenuFixture Fixture(TEXT("SectionKeys.json"));
	FreshDesk(100);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	auto Key = [](const TCHAR* Label) { FPersonalNewInterface::OpenSection(Label); };

	// None open: one opens at its saved place (the first time, in the middle), on the section's key page.
	Key(TEXT("Community"));
	TArray<FString> Open = PersonalUIMenu::OpenWindows();
	if (!TestEqual(TEXT("None open: the key opens one"), Open.Num(), 1))
	{
		return false;
	}
	const FString A = Open[0];
	TestTrue(TEXT("It shows Community on its key page, Fellowship"), Shows(A, TEXT("Community"), TEXT("Fellowship")));
	const FIntRect First = D.Rect(A);
	TestTrue(TEXT("The first time in the middle of the screen"), (Middle(First) - D.GetScreen() / 2).GetMax() <= 1 && (D.GetScreen() / 2 - Middle(First)).GetMax() <= 1);
	// The front window shows the section on its key page: the key closes it.
	Key(TEXT("Community"));
	TestFalse(TEXT("Shown in front on the key page: the key closes it"), PersonalUIMenu::IsOpen(A));
	// Opened again at its saved place.
	Key(TEXT("Community"));
	D.MoveTo(TEXT("Menu1"), FIntPoint(100, 80));
	const FIntRect Moved = D.Rect(TEXT("Menu1"));
	Key(TEXT("Community"));
	TestFalse(TEXT("Closed again"), PersonalUIMenu::IsOpen(TEXT("Menu1")));
	Key(TEXT("Community"));
	TestEqual(TEXT("None open: it opens at its saved place"), D.Rect(TEXT("Menu1")), Moved);
	TestTrue(TEXT("The saved place is the moved one"), Moved.Min == FIntPoint(100, 80));

	// The front window shows the section on another page: the key changes it to the key page, and does not close it.
	PersonalUIMenu::OnPageTab(TEXT("Menu1"), Page(TEXT("Community"), TEXT("Friends")));
	TestTrue(TEXT("Menu1 on Community, Friends"), Shows(TEXT("Menu1"), TEXT("Community"), TEXT("Friends")));
	Key(TEXT("Community"));
	TestTrue(TEXT("Another page of the section in front: the key shows the key page"), PersonalUIMenu::IsOpen(TEXT("Menu1")) && Shows(TEXT("Menu1"), TEXT("Community"), TEXT("Fellowship")));
	TestEqual(TEXT("No new window"), PersonalUIMenu::OpenWindows().Num(), 1);

	// The front window shows another section: it changes to the key's section on its key page.
	Key(TEXT("Spells"));
	TestEqual(TEXT("Another section: no new window"), PersonalUIMenu::OpenWindows().Num(), 1);
	TestTrue(TEXT("The front window shows Spells, Spellbook"), Shows(TEXT("Menu1"), TEXT("Spells"), TEXT("Spellbook")));
	// The key page, not the page the window last showed in that section (that is what a click on the section tab shows).
	PersonalUIMenu::OnPageTab(TEXT("Menu1"), Page(TEXT("Spells"), TEXT("Components")));
	Key(TEXT("Character"));
	TestTrue(TEXT("Character's key: Skills"), Shows(TEXT("Menu1"), TEXT("Character"), TEXT("Skills")));
	Key(TEXT("Spells"));
	TestTrue(TEXT("Spells' key after Components was shown there: Spellbook, the key page"), Shows(TEXT("Menu1"), TEXT("Spells"), TEXT("Spellbook")));

	// Two windows: Menu1 (Spells, Spellbook) behind Menu2 (Character, Skills).
	const FString B = PersonalUIMenu::OpenNew(Section(TEXT("Character")), INDEX_NONE, TEXT("Menu1"), TEXT("test"));
	TestEqual(TEXT("Menu2 in front"), PersonalUIMenu::FrontWindow(), B);
	TestTrue(TEXT("Menu2 on Character, Skills"), Shows(B, TEXT("Character"), TEXT("Skills")));
	// Another open window shows the section on its key page: it comes to the front; nothing closes or changes.
	Key(TEXT("Spells"));
	TestEqual(TEXT("Shown behind on the key page: it comes to the front"), PersonalUIMenu::FrontWindow(), FString(TEXT("Menu1")));
	TestEqual(TEXT("Both still open"), PersonalUIMenu::OpenWindows().Num(), 2);
	TestTrue(TEXT("Menu2 still shows Character, Skills"), Shows(B, TEXT("Character"), TEXT("Skills")));
	// Now in front: the key closes it.
	Key(TEXT("Spells"));
	TestFalse(TEXT("Then in front: the key closes it"), PersonalUIMenu::IsOpen(TEXT("Menu1")));
	TestTrue(TEXT("Menu2 stays"), PersonalUIMenu::IsOpen(B));

	// Another window shows the section, but on another page: the front window changes to the section's key page.
	const FString C = PersonalUIMenu::OpenNew(Section(TEXT("Quests")), Page(TEXT("Quests"), TEXT("Books")), B, TEXT("test"));
	TestTrue(TEXT("A window on Quests, Books"), Shows(C, TEXT("Quests"), TEXT("Books")));
	PersonalUIWindows::Raise(B);
	Key(TEXT("Quests"));
	TestTrue(TEXT("Quests, Books is not the key page: the front window changes to Quests, Contracts"), Shows(B, TEXT("Quests"), TEXT("Contracts")));
	TestTrue(TEXT("The Quests, Books window stays as it was"), Shows(C, TEXT("Quests"), TEXT("Books")));
	TestEqual(TEXT("The front window is still Menu2"), PersonalUIMenu::FrontWindow(), B);
	// The front window shows the section on another page, and another window shows its key page: that one comes to the front, and
	// the front window stays as it was (never two windows on the same section and page).
	PersonalUIWindows::Raise(C);
	Key(TEXT("Quests"));
	TestEqual(TEXT("Quests, Contracts is shown by Menu2: it comes to the front"), PersonalUIMenu::FrontWindow(), B);
	TestTrue(TEXT("The window that was in front stays on Quests, Books"), Shows(C, TEXT("Quests"), TEXT("Books")));
	TestEqual(TEXT("Two windows"), PersonalUIMenu::OpenWindows().Num(), 2);
	// And in front on the key page, the key closes it.
	Key(TEXT("Quests"));
	TestFalse(TEXT("Quests, Contracts in front: the key closes it"), PersonalUIMenu::IsOpen(B));
	TestTrue(TEXT("Quests, Books stays open"), PersonalUIMenu::IsOpen(C));

	// There is no Books key: nothing opens, closes or changes.
	Key(TEXT("Books"));
	TestEqual(TEXT("Books: no window opens or closes"), PersonalUIMenu::OpenWindows().Num(), 1);
	TestTrue(TEXT("Books: the front window is as it was"), Shows(C, TEXT("Quests"), TEXT("Books")));
	PersonalUIMenu::CloseAll(TEXT("test"));

	// Every key page: the first key opens a window, each next one changes it; Backpack has no pages.
	struct FKeyPage
	{
		const TCHAR* Section;
		const TCHAR* Page;
	};
	for (const FKeyPage& Each : {FKeyPage{TEXT("Community"), TEXT("Fellowship")}, FKeyPage{TEXT("Spells"), TEXT("Spellbook")}, FKeyPage{TEXT("Character"), TEXT("Skills")},
		FKeyPage{TEXT("Quests"), TEXT("Contracts")}, FKeyPage{TEXT("World"), TEXT("Map")}, FKeyPage{TEXT("Settings"), TEXT("Game Play")}, FKeyPage{TEXT("Backpack"), nullptr}})
	{
		Key(Each.Section);
		TestTrue(FString::Printf(TEXT("The %s key shows %s, %s"), Each.Section, Each.Section, Each.Page ? Each.Page : TEXT("no page")), Shows(PersonalUIMenu::FrontWindow(), Each.Section, Each.Page));
		TestEqual(FString::Printf(TEXT("The %s key: one window"), Each.Section), PersonalUIMenu::OpenWindows().Num(), 1);
	}
	Key(TEXT("Backpack"));
	TestEqual(TEXT("Backpack in front: its key closes it"), PersonalUIMenu::OpenWindows().Num(), 0);

	// A pinned front window that shows the section on its key page: the key closes it too.
	Key(TEXT("Character"));
	const FString Front = PersonalUIMenu::FrontWindow();
	PersonalUIMenu::SetPinned(Front, true);
	Key(TEXT("Character"));
	TestFalse(TEXT("Pinned and in front: the key closes it"), PersonalUIMenu::IsOpen(Front));
	PersonalUIWindows::Forget(Front);

	// Compass is not a section (stage H): nothing opens or closes.
	const int32 Before = PersonalUIMenu::OpenWindows().Num();
	Key(TEXT("Compass"));
	TestEqual(TEXT("Compass opens nothing"), PersonalUIMenu::OpenWindows().Num(), Before);
	return true;
}

// The key renames: the player's keys carried over in [ACE.InputBindings] and both stored sets, a stop in the middle, once only.
// The removed Books action: gone from the list, its saved keys removed from every set, a stop in the middle, once only.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowKeyRenamesTest, "ACE.Personal.UI.MenuWindow.KeyRenames",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowKeyRenamesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	using namespace PersonalNewInterfaceKeys;
	// The settings of the test's own, never the developer's.
	const FString Previous = GGameUserSettingsIni;
	FConfigFile File;
	File.NoSave = true;
	GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/MenuKeyRenames.ini");
	GConfig->SetFile(GGameUserSettingsIni, &File);
	ON_SCOPE_EXIT
	{
		if (ACEInputBindings::IsEditing())
		{
			ACEInputBindings::Cancel();
		}
		GGameUserSettingsIni = Previous;
		ACEInputBindings::Reload();
	};

	// Labels: Quests and World, no Journal or Map; no Books (gvbz, 2026-11-26).
	TArray<FString> OwnLabels;
	for (const ACEInputBindings::FAction& Action : ACEInputBindings::Actions())
	{
		// Run 2: the page commands (personal.<Section>.<Page>) are on their own page, Main Menu, outside retail's window.
		// The Shortcut Menu's commands (2026-11-29) are on their own page too.
		if (Action.Key.ToString().StartsWith(TEXT("ACE.personal.")) && FString(Action.Page) != TEXT("Main Menu") && FString(Action.Page) != TEXT("Shortcut Menu"))
		{
			OwnLabels.Add(Action.Label);
			TestEqual(FString::Printf(TEXT("%s on the UI page"), *FString(Action.Label)), FString(Action.Page), FString(TEXT("UI")));
		}
	}
	TestEqual(TEXT("The own actions in order (the UI page of the keyboard layout window)"), FString::Join(OwnLabels, TEXT(", ")), FString(TEXT("Backpack, Compass, Wiki Window, Find Target, Hide UI, Autopack, Global Inventory")));
	// Automation build 4 (2026-12-07): Find Target after Wiki Window. Hide UI (2026-12-08): Hide UI after Find Target.
	TestEqual(TEXT("Quests' id"), ActionKey(TEXT("Quests")).ToString(), FString(TEXT("ACE.personal.Quests")));
	TestEqual(TEXT("World's id"), ActionKey(TEXT("World")).ToString(), FString(TEXT("ACE.personal.World")));

	// A player with keys on the old ids: the active set and both stored sets.
	const TCHAR* Active = TEXT("ACE.InputBindings");
	const TCHAR* Retail = TEXT("Personal.InputBindings.Retail");
	const TCHAR* New = TEXT("Personal.InputBindings.NewInterface");
	auto Set = [](const TCHAR* S, const TCHAR* K, const TCHAR* V) { GConfig->SetString(S, K, V, GGameUserSettingsIni); };
	auto Get = [](const TCHAR* S, const TCHAR* K) { FString V; return GConfig->GetString(S, K, V, GGameUserSettingsIni) ? V : FString(TEXT("(none)")); };
	Set(Active, TEXT("ACE.personal.Journal.0"), TEXT("J|0|0|0|0"));
	Set(Active, TEXT("ACE.personal.Map.1"), TEXT("M|1|0|0|0"));
	Set(Active, TEXT("ACE.personal.Map.0"), TEXT("None|0|0|0|0"));
	Set(Active, TEXT("KeymapFileName"), TEXT("player.keymap"));
	Set(Retail, TEXT("ACE.personal.Journal.0"), TEXT("F5|0|0|0|0"));
	Set(Retail, TEXT("KeymapFileName"), TEXT("acclient.keymap"));
	Set(New, TEXT("ACE.personal.Map.0"), TEXT("M|0|0|0|0"));
	Set(New, TEXT("ACE.personal.Journal.2"), TEXT("Gamepad_FaceButton_Top|0|0|0|0|Gamepad_LeftShoulder"));
	// A key the player already bound on the new id is kept.
	Set(New, TEXT("ACE.personal.World.1"), TEXT("F9|0|0|0|0"));
	Set(New, TEXT("ACE.personal.Map.1"), TEXT("F8|0|0|0|0"));
	Set(New, TEXT("KeymapFileName"), TEXT("acclient.keymap"));
	// Saved keys of the removed Books action, in every set: a key, an explicit empty slot, a gamepad combination.
	Set(Active, TEXT("ACE.personal.Books.0"), TEXT("K|0|0|0|0"));
	Set(Active, TEXT("ACE.personal.Books.2"), TEXT("None|0|0|0|0"));
	Set(Retail, TEXT("ACE.personal.Books.0"), TEXT("F6|0|0|0|0"));
	Set(New, TEXT("ACE.personal.Books.1"), TEXT("B|1|0|0|0"));
	Set(New, TEXT("ACE.personal.Books.0"), TEXT("Gamepad_FaceButton_Left|0|0|0|0|Gamepad_LeftShoulder"));
	ACEInputBindings::Reload();

	// Stopped after the copy: the new lines are there and the old ones too; nothing is lost.
	TestEqual(TEXT("Copy step: six lines copied"), RenameActions(true), 6);
	TestEqual(TEXT("Copy step: Quests in the active set"), Get(Active, TEXT("ACE.personal.Quests.0")), FString(TEXT("J|0|0|0|0")));
	TestEqual(TEXT("Copy step: Journal still there"), Get(Active, TEXT("ACE.personal.Journal.0")), FString(TEXT("J|0|0|0|0")));
	TestEqual(TEXT("Copy step: World kept the player's own key"), Get(New, TEXT("ACE.personal.World.1")), FString(TEXT("F9|0|0|0|0")));
	// The next start finishes it: nothing copied again, the old lines removed.
	TestEqual(TEXT("Next start: seven old lines removed"), RenameActions(), 7);
	struct FLine
	{
		const TCHAR* Section;
		const TCHAR* Key;
		const TCHAR* Value;
	};
	const FLine Lines[] = {
		{Active, TEXT("ACE.personal.Quests.0"), TEXT("J|0|0|0|0")},
		{Active, TEXT("ACE.personal.World.1"), TEXT("M|1|0|0|0")},
		{Active, TEXT("ACE.personal.World.0"), TEXT("None|0|0|0|0")},
		{Retail, TEXT("ACE.personal.Quests.0"), TEXT("F5|0|0|0|0")},
		{New, TEXT("ACE.personal.World.0"), TEXT("M|0|0|0|0")},
		{New, TEXT("ACE.personal.Quests.2"), TEXT("Gamepad_FaceButton_Top|0|0|0|0|Gamepad_LeftShoulder")},
		{New, TEXT("ACE.personal.World.1"), TEXT("F9|0|0|0|0")},
	};
	for (const FLine& Line : Lines)
	{
		TestEqual(FString::Printf(TEXT("[%s] %s"), Line.Section, Line.Key), Get(Line.Section, Line.Key), FString(Line.Value));
	}
	for (const TCHAR* S : {Active, Retail, New})
	{
		for (int32 Slot = 0; Slot < ACEInputBindings::BindingSlots; ++Slot)
		{
			TestEqual(FString::Printf(TEXT("[%s] no Journal.%d"), S, Slot), Get(S, *FString::Printf(TEXT("ACE.personal.Journal.%d"), Slot)), FString(TEXT("(none)")));
			TestEqual(FString::Printf(TEXT("[%s] no Map.%d"), S, Slot), Get(S, *FString::Printf(TEXT("ACE.personal.Map.%d"), Slot)), FString(TEXT("(none)")));
		}
	}
	// A second start does nothing.
	TestEqual(TEXT("A second start changes nothing"), RenameActions(), 0);

	// Books: the renames left its lines alone. Removed line by line, so a stop in the middle leaves only lines the next start removes.
	TestEqual(TEXT("Books: the renames did not touch its lines"), Get(Active, TEXT("ACE.personal.Books.0")), FString(TEXT("K|0|0|0|0")));
	// 2026-11-30 (gvbz, audit): the six section commands are removed too (Quests and World among them: their lines, just moved, go next).
	TestEqual(TEXT("Books and the six section commands are the removed actions"), RemovedLabels().Num(), 7);
	TestEqual(TEXT("Books: stopped after two lines"), RemoveActions(2), 2);
	TestEqual(TEXT("Books: the active set's lines are gone"), Get(Active, TEXT("ACE.personal.Books.0")) + Get(Active, TEXT("ACE.personal.Books.2")), FString(TEXT("(none)(none)")));
	TestEqual(TEXT("Books: the stored retail set's line is still there"), Get(Retail, TEXT("ACE.personal.Books.0")), FString(TEXT("F6|0|0|0|0")));
	TestEqual(TEXT("Books: the stored new set's lines are still there"), Get(New, TEXT("ACE.personal.Books.1")), FString(TEXT("B|1|0|0|0")));
	// The other three of Books, and the seven of Quests and World (three in the active set, one in the stored retail set, three in the new one).
	TestEqual(TEXT("Books: the next start removes the other three, and Quests' and World's seven"), RemoveActions(), 10);
	for (const TCHAR* S : {Active, Retail, New})
	{
		for (int32 Slot = 0; Slot < ACEInputBindings::BindingSlots; ++Slot)
		{
			TestEqual(FString::Printf(TEXT("[%s] no Books.%d"), S, Slot), Get(S, *FString::Printf(TEXT("ACE.personal.Books.%d"), Slot)), FString(TEXT("(none)")));
		}
	}
	TestEqual(TEXT("Books: a second start changes nothing"), RemoveActions(), 0);
	// 2026-11-30: Quests and World are removed commands now: their saved lines are gone as well.
	for (const FLine& Line : Lines)
	{
		TestEqual(FString::Printf(TEXT("After the removal: no [%s] %s"), Line.Section, Line.Key), Get(Line.Section, Line.Key), FString(TEXT("(none)")));
	}
	TestEqual(TEXT("After Books: the keymap file name stays"), Get(Active, TEXT("KeymapFileName")), FString(TEXT("player.keymap")));
	// No Books action is left to bind, and the Books label opens nothing.
	TestNull(TEXT("No Books action"), ACEInputBindings::Actions().FindByPredicate([](const ACEInputBindings::FAction& A) { return A.Key.ToString() == TEXT("ACE.personal.Books"); }));

	// 2026-11-30 (gvbz, audit): Quests and World are no commands any more, so there is no key of theirs to see in a set.
	TestNull(TEXT("No Quests action"), ACEInputBindings::Actions().FindByPredicate([](const ACEInputBindings::FAction& A) { return A.Key.ToString() == TEXT("ACE.personal.Quests"); }));
	TestNull(TEXT("No World action"), ACEInputBindings::Actions().FindByPredicate([](const ACEInputBindings::FAction& A) { return A.Key.ToString() == TEXT("ACE.personal.World"); }));

	// The retail keymap export still works with the new ids bound (stage A's skip covers them).
	const FString ExportPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIMenu/Renamed.keymap");
	FString Error;
	TestTrue(TEXT("Save As succeeds after the renames and removals"), ACEInputBindings::ExportRetailKeymapFile(ExportPath, Error));
	TestEqual(TEXT("No export error"), Error, FString());
	FString Text;
	FFileHelper::LoadFileToString(Text, *ExportPath);
	TestFalse(TEXT("The own actions are not in the retail keymap"), Text.Contains(TEXT("personal")));
	return true;
}

// Moving needs Quick-show (Left Control), with the UI lock on or off; the pinned look (the thin line on the window's outer edge,
// the page in place, flush against the screen's left, right and bottom edges); pinned with Quick-show the whole window shows, its
// tabs and buttons work and it moves by its top.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowPinTest, "ACE.Personal.UI.MenuWindow.Pin",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowPinTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	FMenuFixture Fixture(TEXT("Pin.json"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FIntPoint Screen = FreshDesk(Step);
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		FHitScene Scene(DeskRoot(), Screen);
		for (const TCHAR* Name : {TEXT("Backpack"), TEXT("Community")})
		{
			const FString Where = FString::Printf(TEXT("%d%% %s"), Step, Name);
			D.Options = FPersonalUIDeskOptions();
			const FString Id = PersonalUIMenu::OpenNew(Section(Name), INDEX_NONE, FString(), TEXT("test"));
			Scene.Paint();
			const TSharedPtr<SPersonalUIMenuWindow> W = PersonalUIMenu::FindWidget(Id);
			if (!TestTrue(Where + TEXT(": open"), W.IsValid()))
			{
				continue;
			}
			const int32 F = D.FramePx(Id);
			const int32 Rows = PersonalUIMenu::RowsPx(Section(Name), Step);
			const FIntRect R = D.Rect(Id);
			const FIntRect PageRect = RectOf(W->GetPage());
			TestEqual(Where + TEXT(": the page under the rows"), PageRect, FIntRect(R.Min + FIntPoint(F, F + Rows), R.Max - FIntPoint(F, F)));
			const FIntRect Row = RectOf(W->GetSectionRow());
			TestEqual(Where + TEXT(": the section row at the inside's top"), Row, FIntRect(R.Min + FIntPoint(F, F), FIntPoint(R.Max.X - F, R.Min.Y + F + PersonalUIMenu::SectionRowPx(Step))));
			const TArray<TSharedPtr<SPersonalUITab>>& Tabs = W->GetSectionTabs()->GetTabs();
			const FIntRect LastTab = RectOf(Tabs.Last());
			const FIntRect Pin = RectOf(W->GetPinButton());
			const FIntRect CloseRect = RectOf(W->GetCloseButton());
			// The empty part of the section row: between the last tab and Pin.
			const FIntPoint Empty((LastTab.Max.X + Pin.Min.X) / 2, Row.Min.Y + Row.Height() / 2);
			const FIntPoint TopLine(R.Min.X + R.Width() / 3, R.Min.Y + F / 2);

			// The UI lock (2026-11-26), as the plugin windows follow it. Locked and no Quick-show: nothing moves the window: no move
			// zone, no move cursor, no drag.
			{
				const FString Lock = Where + TEXT(", UI locked");
				D.Options.bQuickShow = false;
				D.Options.bUiLocked = true;
				TestFalse(Lock + TEXT(", no Ctrl: it cannot be moved"), D.CanManipulate(Id));
				TestTrue(Lock + TEXT(", no Ctrl: the top line does not move it"), D.ZoneAt(Id, TopLine - R.Min) != EPersonalUIZone::Move);
				TestTrue(Lock + TEXT(", no Ctrl: the section row does not move it"), D.ZoneAt(Id, Empty - R.Min) != EPersonalUIZone::Move);
				TestTrue(Lock + TEXT(", no Ctrl: no move cursor on the empty section row"), Scene.CursorAt(Empty) == EMouseCursor::Default);
				TestTrue(Lock + TEXT(", no Ctrl: no move cursor on the top line"), Scene.CursorAt(TopLine) == EMouseCursor::Default);
				for (const FIntPoint& At : {Empty, TopLine})
				{
					Scene.Press(At);
					TestFalse(Lock + TEXT(", no Ctrl: a press starts no drag"), D.IsDragging());
					Scene.Release(At);
				}
				TestEqual(Lock + TEXT(", no Ctrl: the window stays"), D.Rect(Id), R);
			}
			// Locked with Quick-show held, and unlocked with or without it (a plain drag): moving by the top line of the frame and
			// the empty parts of the section row; the tabs and window buttons keep their presses. No resizing.
			struct FLockCase
			{
				bool bLocked;
				bool bQuickShow;
				const TCHAR* Name;
			};
			for (const FLockCase& Case : {FLockCase{true, true, TEXT(", UI locked, Ctrl held")}, FLockCase{false, false, TEXT(", UI unlocked, no Ctrl")},
				FLockCase{false, true, TEXT(", UI unlocked, Ctrl held")}})
			{
				const FString Lock = Where + Case.Name;
				D.Options.bUiLocked = Case.bLocked;
				D.Options.bQuickShow = Case.bQuickShow;
				TestTrue(Lock + TEXT(": it can be moved"), D.CanManipulate(Id));
				TestTrue(Lock + TEXT(": the top line moves"), D.ZoneAt(Id, TopLine - R.Min) == EPersonalUIZone::Move);
				TestTrue(Lock + TEXT(": the left frame does not"), D.ZoneAt(Id, FIntPoint(1, R.Height() / 2)) == EPersonalUIZone::None);
				// Stage D3: Backpack's bottom edge makes the window taller (slot rows); the other sections do not resize.
				const bool bBackpack = Section(Name) == 0;
				TestTrue(Lock + (bBackpack ? TEXT(": the bottom frame resizes (Backpack)") : TEXT(": the bottom frame does not (no resizing)")),
					D.ZoneAt(Id, FIntPoint(R.Width() / 2, R.Height() - 2)) == (bBackpack ? EPersonalUIZone::Bottom : EPersonalUIZone::None));
				TestTrue(Lock + TEXT(": the page does not"), D.ZoneAt(Id, Middle(PageRect) - R.Min) == EPersonalUIZone::Body);
				TestTrue(Lock + TEXT(": the move cursor on the empty section row"), Scene.CursorAt(Empty) == EMouseCursor::CardinalCross);
				TestTrue(Lock + TEXT(": the move cursor on the top line"), Scene.CursorAt(TopLine) == EMouseCursor::CardinalCross);
				TestTrue(Lock + TEXT(": no move cursor on a tab"), Scene.CursorAt(Middle(RectOf(Tabs[2]))) == EMouseCursor::Default);
				TestTrue(Lock + TEXT(": no move cursor on Pin"), Scene.CursorAt(Middle(Pin)) == EMouseCursor::Default);
				Scene.Press(Empty);
				TestTrue(Lock + TEXT(": the empty section row starts a move"), D.IsDragging() && D.GetDragZone() == EPersonalUIZone::Move);
				Scene.Release(Empty);
				TestFalse(Lock + TEXT(": the move ends on the release"), D.IsDragging());
				TestEqual(Lock + TEXT(": a press and release in place leaves the window where it was"), D.Rect(Id), R);
				for (const EPersonalUIZone Zone : {EPersonalUIZone::Left, EPersonalUIZone::Right, EPersonalUIZone::Bottom, EPersonalUIZone::BottomRight})
				{
					if (bBackpack && Zone == EPersonalUIZone::Bottom)
					{
						TestTrue(Lock + TEXT(": the bottom edge's resize starts (Backpack)"), D.BeginDrag(Id, Zone));
						D.EndDrag();
						continue;
					}
					TestFalse(Lock + FString::Printf(TEXT(": no resize starts (zone %d)"), int32(Zone)), D.BeginDrag(Id, Zone));
				}
			}
			{
				// The lock switched on during a plain drag: the drag ends where it is, and no new one starts.
				D.Options.bUiLocked = false;
				D.Options.bQuickShow = false;
				const FIntPoint Delta(Css(10.f, Step), Css(6.f, Step));
				TestTrue(Where + TEXT(", UI unlocked: a plain drag starts"), D.BeginDrag(Id, EPersonalUIZone::Move));
				D.DragTo(Delta, true);
				D.Options.bUiLocked = true;
				TestFalse(Where + TEXT(": the UI locked during the drag: no longer movable"), D.CanManipulate(Id));
				D.EndDrag();
				TestEqual(Where + TEXT(": the UI locked during the drag: it ends where it was"), D.Rect(Id).Min, R.Min + Delta);
				TestFalse(Where + TEXT(": the UI locked: no new drag starts"), D.BeginDrag(Id, EPersonalUIZone::Move));
				D.MoveTo(Id, R.Min);
				Scene.Paint();
				TestEqual(Where + TEXT(": back where it was"), D.Rect(Id), R);
			}
			D.Options.bUiLocked = true;

			// The tabs work with Quick-show held or not: a tab keeps its press, and its release changes the section.
			for (const bool bQuickShow : {false, true})
			{
				D.Options.bQuickShow = bQuickShow;
				const TSharedPtr<SWidget> TookTab = Scene.Press(Middle(RectOf(Tabs[2])));
				TestTrue(Where + (bQuickShow ? TEXT(", Ctrl held") : TEXT(", no Ctrl")) + TEXT(": a tab keeps its press"), TookTab == Tabs[2] && !D.IsDragging());
				Scene.Release(Middle(RectOf(Tabs[2])));
				TestEqual(Where + (bQuickShow ? TEXT(", Ctrl held") : TEXT(", no Ctrl")) + TEXT(": and changes the section"), PersonalUIMenu::SectionOf(Id), 2);
				PersonalUIMenu::Show(Id, Section(Name), INDEX_NONE, TEXT("test"));
				Scene.Paint();
			}
			D.Options.bQuickShow = true;
			if (W->GetPageTabs())
			{
				const FIntRect PageRow = RectOf(W->GetPageRow());
				const FIntPoint EmptyPageRow(PageRow.Max.X - Css(40.f, Step), PageRow.Min.Y + PageRow.Height() / 2);
				Scene.Press(EmptyPageRow);
				TestFalse(Where + TEXT(": the empty page tab row does not move it"), D.IsDragging());
				Scene.Release(EmptyPageRow);
			}
			Scene.Press(Middle(PageRect));
			TestFalse(Where + TEXT(": the page does not move it"), D.IsDragging());
			Scene.Release(Middle(PageRect));
			// A drag by the empty section row moves the window.
			if (D.BeginDrag(Id, D.ZoneAt(Id, Empty - R.Min)))
			{
				D.DragTo(FIntPoint(-Css(30.f, Step), -Css(20.f, Step)), false);
				D.EndDrag();
			}
			TestEqual(Where + TEXT(": dragged by the section row"), D.Rect(Id).Min, R.Min - FIntPoint(Css(30.f, Step), Css(20.f, Step)));
			D.Options.bQuickShow = false;
			Scene.Paint();
			const FIntRect R2 = D.Rect(Id);
			const FIntRect Page2 = RectOf(W->GetPage());
			const FIntPoint Shift2 = R2.Min - R.Min;
			const FIntPoint Empty2 = Empty + Shift2;
			const FIntRect Pin2(Pin.Min + Shift2, Pin.Max + Shift2);

			// Pin: no frame, no tabs, no window buttons. One line on the window's outermost pixels at the left, right and bottom and
			// on the row above the page; the page in place.
			Scene.Click(Middle(RectOf(W->GetPinButton())));
			TestTrue(Where + TEXT(": Pin pins it"), PersonalUIMenu::IsPinned(Id));
			Scene.Paint();
			TestEqual(Where + TEXT(": pinned, the page has not moved"), RectOf(W->GetPage()), Page2);
			TestFalse(Where + TEXT(": pinned, the chrome is hidden"), D.IsChromeShown(Id));
			const int32 Line = D.PinnedLinePx();
			const FIntRect Pinned = D.PinnedRect(Id);
			TestEqual(Where + TEXT(": the line is 1 css px"), Line, PersonalUISizes::Px(ESize::Outline, Step));
			TestEqual(Where + TEXT(": pinned, the window's whole width from the row above the page to its bottom"), Pinned, FIntRect(R2.Min.X, Page2.Min.Y - Line, R2.Max.X, R2.Max.Y));
			TestEqual(Where + TEXT(": the page a frame's width inside the pinned window's left, right and bottom"), Page2, FIntRect(Pinned.Min.X + F, Pinned.Min.Y + Line, Pinned.Max.X - F, Pinned.Max.Y - F));
			// Hits: what the pinned window shows is a piece (the line, the ground between the line and the page, the page); the room
			// of the hidden rows above it is not, and a press there goes to the world.
			const int32 MidX = Pinned.Min.X + Pinned.Width() / 2, MidY = Pinned.Min.Y + Pinned.Height() / 2;
			TestFalse(Where + TEXT(": pinned, the section row's place takes no press (it goes to the world)"), Scene.IsOverPiece(Empty2) || !Scene.WindowAt(Empty2).IsEmpty());
			TestFalse(Where + TEXT(": pinned, the row above the line takes no press"), Scene.IsOverPiece(FIntPoint(MidX, Pinned.Min.Y - 1)));
			TestTrue(Where + TEXT(": pinned, the page is a piece"), Scene.IsOverPiece(Middle(Page2)) && Scene.WindowAt(Middle(Page2)) == Id);
			for (const FIntPoint& At : {FIntPoint(MidX, Pinned.Min.Y), FIntPoint(Pinned.Min.X, MidY), FIntPoint(Pinned.Max.X - 1, MidY), FIntPoint(MidX, Pinned.Max.Y - 1),
				FIntPoint(Pinned.Min.X + F / 2, MidY), FIntPoint(MidX, Pinned.Max.Y - F / 2 - 1), Pinned.Min, Pinned.Max - FIntPoint(1, 1)})
			{
				TestTrue(FString::Printf(TEXT("%s: pinned, the line and the ground out to it are a piece (at %d,%d of the pinned window)"), *Where, At.X - Pinned.Min.X, At.Y - Pinned.Min.Y),
					Scene.IsOverPiece(At) && Scene.WindowAt(At) == Id);
			}
			// Pinned, nothing moves it without Quick-show, with the UI locked or unlocked; and Pin and Close are nowhere.
			for (const bool bLocked : {true, false})
			{
				const FString Lock = Where + (bLocked ? TEXT(": pinned, UI locked") : TEXT(": pinned, UI unlocked"));
				D.Options.bUiLocked = bLocked;
				TestFalse(Lock + TEXT(", no Ctrl: it cannot be moved"), D.CanManipulate(Id));
				TestFalse(Lock + TEXT(", no Ctrl: no drag starts"), D.BeginDrag(Id, EPersonalUIZone::Move));
				for (const FIntPoint& At : {FIntPoint(MidX, Pinned.Min.Y), FIntPoint(MidX, Pinned.Min.Y + Css(2.f, Step)), Empty2, FIntPoint(R2.Min.X + R2.Width() / 3, R2.Min.Y + F / 2)})
				{
					TestTrue(Lock + TEXT(", no Ctrl: nothing at its top moves it"), D.ZoneAt(Id, At - R2.Min) != EPersonalUIZone::Move);
					TestTrue(Lock + TEXT(", no Ctrl: no move cursor at its top"), Scene.CursorAt(At) == EMouseCursor::Default);
					Scene.Press(At);
					TestFalse(Lock + TEXT(", no Ctrl: a press at its top starts no drag"), D.IsDragging());
					Scene.Release(At);
				}
				TestEqual(Lock + TEXT(", no Ctrl: it stays"), D.Rect(Id), R2);
			}
			D.Options.bUiLocked = true;
			auto HitsWindowButton = [&](FIntPoint At)
			{
				return Scene.PathAt(At).ContainsByPredicate([&W](const FWidgetAndPointer& E) { return E.Widget == W->GetPinButton() || E.Widget == W->GetCloseButton(); });
			};
			bool bButtonSomewhere = HitsWindowButton(Middle(Pin2));
			for (int32 Y = Pinned.Min.Y; Y < Pinned.Max.Y; Y += Css(10.f, Step))
			{
				for (int32 X = Pinned.Min.X; X < Pinned.Max.X; X += Css(10.f, Step))
				{
					bButtonSomewhere |= HitsWindowButton(FIntPoint(X, Y));
				}
			}
			TestFalse(Where + TEXT(": pinned, no window button anywhere, on the page or where the section row was"), bButtonSomewhere);

			// Flush against the screen's left, right and bottom edges: the line lies on the screen's first or last pixel. The whole
			// window is kept on screen, so at the top the room of the hidden rows stays above the line.
			{
				const FIntRect Before = D.Rect(Id);
				D.MoveTo(Id, FIntPoint(-9000, 9000));
				TestEqual(Where + TEXT(": pinned at the bottom left, the line on the screen's first column"), D.PinnedRect(Id).Min.X, 0);
				TestEqual(Where + TEXT(": pinned at the bottom left, the line on the screen's last row"), D.PinnedRect(Id).Max.Y, Screen.Y);
				Scene.Paint();
				TestTrue(Where + TEXT(": pinned at the bottom left, the screen's corner pixel is the window's"), Scene.WindowAt(FIntPoint(0, Screen.Y - 1)) == Id);
				TestEqual(Where + TEXT(": pinned at the bottom left, the page a frame's width from the screen's edges"), RectOf(W->GetPage()).Min.X, F);
				TestEqual(Where + TEXT(": pinned at the bottom left, the page's foot a frame's width over the screen's bottom"), RectOf(W->GetPage()).Max.Y, Screen.Y - F);
				D.MoveTo(Id, FIntPoint(9000, 9000));
				TestEqual(Where + TEXT(": pinned at the bottom right, the line on the screen's last column"), D.PinnedRect(Id).Max.X, Screen.X);
				TestEqual(Where + TEXT(": pinned at the bottom right, the line on the screen's last row"), D.PinnedRect(Id).Max.Y, Screen.Y);
				D.MoveTo(Id, FIntPoint(-9000, -9000));
				TestEqual(Where + TEXT(": pinned at the top left, the whole window is kept on screen"), D.Rect(Id).Min, FIntPoint(0, 0));
				TestEqual(Where + TEXT(": pinned at the top, the room of the hidden rows stays above the line"), D.PinnedRect(Id).Min.Y, F + Rows - Line);
				// The same by a drag with Quick-show held.
				D.Options.bQuickShow = true;
				if (TestTrue(Where + TEXT(": pinned, Ctrl held: a drag starts"), D.BeginDrag(Id, EPersonalUIZone::Move)))
				{
					D.DragTo(FIntPoint(-9000, 9000), false);
					D.EndDrag();
				}
				D.Options.bQuickShow = false;
				TestTrue(Where + TEXT(": dragged to the bottom left, flush"), D.PinnedRect(Id).Min.X == 0 && D.PinnedRect(Id).Max.Y == Screen.Y);
				D.MoveTo(Id, Before.Min);
				Scene.Paint();
				TestEqual(Where + TEXT(": back where it was"), RectOf(W->GetPage()), Page2);
			}

			// Quick-show held: the whole window shows again, with Pin (on) and Close in their usual place; nothing has moved.
			D.Options.bQuickShow = true;
			Scene.Paint();
			TestTrue(Where + TEXT(": Quick-show, the whole window shows"), D.IsChromeShown(Id));
			TestEqual(Where + TEXT(": Quick-show, the page has not moved"), RectOf(W->GetPage()), Page2);
			TestEqual(Where + TEXT(": Quick-show, Pin in its usual place"), RectOf(W->GetPinButton()), Pin2);
			TestEqual(Where + TEXT(": Quick-show, Close in its usual place"), RectOf(W->GetCloseButton()), FIntRect(CloseRect.Min + Shift2, CloseRect.Max + Shift2));
			// The pointer has left the button it clicked (the test's presses send no leave of their own).
			W->GetPinButton()->OnMouseLeave(FPointerEvent());
			TestTrue(Where + TEXT(": Quick-show, Pin shows on (") + W->GetPinButton()->GetBrushName().ToString() + TEXT(")"),
				W->GetPinButton()->GetBrushName() == SPersonalUIWindowButton::BrushName(EPersonalUIWindowButton::Pin, EPersonalUIPressLook::Ready, true));
			TestTrue(Where + TEXT(": Quick-show, the section row is the window's again"), Scene.IsOverPiece(Empty2) && Scene.WindowAt(Empty2) == Id);
			TestTrue(Where + TEXT(": Quick-show, Pin is hit in the section row"), HitsWindowButton(Middle(Pin2)));
			// Sections and pages can be changed as when not pinned.
			Scene.Click(Middle(RectOf(Tabs[2])));
			TestTrue(Where + TEXT(": Quick-show, a section tab changes the section"), PersonalUIMenu::SectionOf(Id) == 2 && PersonalUIMenu::IsPinned(Id));
			if (const TSharedPtr<SPersonalUITabs> PageTabs = W->GetPageTabs())
			{
				Scene.Click(Middle(RectOf(PageTabs->GetTabs().Last())));
				TestEqual(Where + TEXT(": Quick-show, a page tab changes the page"), PersonalUIMenu::PageOf(Id), PageTabs->GetTabs().Num() - 1);
			}
			PersonalUIMenu::Show(Id, Section(Name), INDEX_NONE, TEXT("test"));
			Scene.Paint();
			TestEqual(Where + TEXT(": Quick-show, back on its section, the page where it was"), RectOf(W->GetPage()), Page2);
			// It moves by its top, as when not pinned: the frame's top line and the empty parts of the section row.
			TestTrue(Where + TEXT(": Quick-show, the top line moves"), D.ZoneAt(Id, FIntPoint(R2.Width() / 3, F / 2)) == EPersonalUIZone::Move);
			TestTrue(Where + TEXT(": Quick-show, the move cursor on the empty section row"), Scene.CursorAt(Empty2) == EMouseCursor::CardinalCross);
			TestTrue(Where + TEXT(": Quick-show, the page does not move it"), D.ZoneAt(Id, Middle(Page2) - R2.Min) == EPersonalUIZone::Body);
			Scene.Press(Empty2);
			TestTrue(Where + TEXT(": Quick-show, a press on the empty section row starts a move"), D.IsDragging() && D.GetDragZone() == EPersonalUIZone::Move);
			D.DragTo(FIntPoint(Css(12.f, Step), Css(8.f, Step)), false);
			Scene.Release(Empty2);
			TestFalse(Where + TEXT(": Quick-show, the drag ends on the release"), D.IsDragging());
			const FIntPoint Shift3(Css(12.f, Step), Css(8.f, Step));
			TestEqual(Where + TEXT(": Quick-show, the pinned window moved by the pointer"), D.Rect(Id).Min, R2.Min + Shift3);
			const FIntRect Page3(Page2.Min + Shift3, Page2.Max + Shift3);
			const FIntPoint Empty3 = Empty2 + Shift3;
			// Pinned with Quick-show held, the UI lock changes nothing: it moves, locked or unlocked.
			for (const bool bLocked : {false, true})
			{
				D.Options.bUiLocked = bLocked;
				TestTrue(Where + (bLocked ? TEXT(": Quick-show, UI locked") : TEXT(": Quick-show, UI unlocked")) + TEXT(": the top line still moves"),
					D.CanManipulate(Id) && D.ZoneAt(Id, FIntPoint(R2.Width() / 3, F / 2)) == EPersonalUIZone::Move);
			}

			// Letting go of Quick-show returns the pinned look.
			D.Options.bQuickShow = false;
			Scene.Paint();
			TestFalse(Where + TEXT(": let go, the chrome is hidden again"), D.IsChromeShown(Id));
			TestEqual(Where + TEXT(": let go, the page where the move left it"), RectOf(W->GetPage()), Page3);
			TestFalse(Where + TEXT(": let go, the section row's place takes no press"), Scene.IsOverPiece(Empty3));
			TestTrue(Where + TEXT(": let go, the top line does not move it"), D.ZoneAt(Id, FIntPoint(R2.Width() / 3, F / 2)) != EPersonalUIZone::Move);

			// Pin (on), with Quick-show held, unpins; the page stays.
			D.Options.bQuickShow = true;
			Scene.Paint();
			Scene.Click(Middle(RectOf(W->GetPinButton())));
			TestFalse(Where + TEXT(": Quick-show, Pin unpins it"), PersonalUIMenu::IsPinned(Id));
			D.Options.bQuickShow = false;
			Scene.Paint();
			TestEqual(Where + TEXT(": unpinned, the page has not moved"), RectOf(W->GetPage()), Page3);
			TestTrue(Where + TEXT(": unpinned, the section row is back"), Scene.IsOverPiece(Empty3) && Scene.WindowAt(Empty3) == Id);
			// Pinned, with Quick-show held, Close closes it.
			PersonalUIMenu::SetPinned(Id, true);
			D.Options.bQuickShow = true;
			Scene.Paint();
			Scene.Click(Middle(RectOf(W->GetCloseButton())));
			TestFalse(Where + TEXT(": Quick-show, Close closes it"), PersonalUIMenu::IsOpen(Id));
			D.Options = FPersonalUIDeskOptions();
			PersonalUIWindows::Forget(Id);
		}
	}
	return true;
}

// Escape (2026-11-30, the audit): the window opened last first, then the one before it, a main menu window as every other window; a
// pinned one is passed over.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowEscapeTest, "ACE.Personal.UI.MenuWindow.Escape",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowEscapeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	FMenuFixture Fixture(TEXT("Escape.json"));
	FreshDesk(100);
	FPersonalNewInterface::SetActive(true);
	const FString A = PersonalUIMenu::OpenNew(Section(TEXT("Community")), INDEX_NONE, FString(), TEXT("test"));
	PersonalUIWindows::Open(*PersonalUIFrameTest::FindSpec(TEXT("TestFixed")), PersonalUIFrameTest::MakeBody(TEXT("TestFixed")));
	const FString B = PersonalUIMenu::OpenNew(Section(TEXT("Spells")), INDEX_NONE, A, TEXT("test"));
	const FString C = PersonalUIMenu::OpenNew(Section(TEXT("World")), INDEX_NONE, B, TEXT("test"));
	PersonalUIMenu::SetPinned(C, true);
	TestEqual(TEXT("The front window is the pinned World window"), PersonalUIWindows::Desk().Order().Last(), C);
	// Opened in the order Community, TestFixed, Spells, World (pinned).
	TestTrue(TEXT("Escape 1 consumed"), FPersonalNewInterface::HandleEscape(false));
	TestFalse(TEXT("Escape 1: the window opened last that is not pinned (Spells)"), PersonalUIMenu::IsOpen(B));
	TestTrue(TEXT("Escape 1: the pinned one stays, and the windows opened before"), PersonalUIMenu::IsOpen(C) && PersonalUIMenu::IsOpen(A) && PersonalUIWindows::IsOpen(TEXT("TestFixed")));
	TestTrue(TEXT("Escape 2 consumed"), FPersonalNewInterface::HandleEscape(false));
	TestFalse(TEXT("Escape 2: the one opened before it (the pop-up window TestFixed)"), PersonalUIWindows::IsOpen(TEXT("TestFixed")));
	TestEqual(TEXT("Escape 2: the other main menu windows still open"), PersonalUIMenu::OpenWindows().Num(), 2);
	TestTrue(TEXT("Escape 3 consumed"), FPersonalNewInterface::HandleEscape(false));
	TestFalse(TEXT("Escape 3: the one opened first (Community)"), PersonalUIMenu::IsOpen(A));
	TestFalse(TEXT("Escape 4: only the pinned window is left; the key goes to retail"), FPersonalNewInterface::HandleEscape(false));
	TestFalse(TEXT("Use-with active: the key goes to retail"), FPersonalNewInterface::HandleEscape(true));
	PersonalUIMenu::SetPinned(C, false);
	TestFalse(TEXT("Use-with active: nothing closes"), FPersonalNewInterface::HandleEscape(true) || !PersonalUIMenu::IsOpen(C));
	TestTrue(TEXT("Unpinned, Escape closes it"), FPersonalNewInterface::HandleEscape(false) && !PersonalUIMenu::IsOpen(C));
	return true;
}

// Saved state per window id (place, pin) across an Interface Scale step change; the section and page while open.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowSaveTest, "ACE.Personal.UI.MenuWindow.Save",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowSaveTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	FMenuFixture Fixture(TEXT("Save.json"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FVector2D ScreenCss(1600.0, 1000.0);
	FreshDesk(100, ScreenCss);
	const FString A = PersonalUIMenu::OpenNew(Section(TEXT("Community")), Page(TEXT("Community"), TEXT("Fellowship")), FString(), TEXT("test"));
	const FString B = PersonalUIMenu::OpenNew(Section(TEXT("Settings")), Page(TEXT("Settings"), TEXT("Chat")), A, TEXT("test"));
	D.MoveTo(A, FIntPoint(120, 60));
	PersonalUIMenu::SetPinned(B, true);
	auto Share = [&D](const FString& Id)
	{
		const FIntRect R = D.Rect(Id);
		return FVector2D(double(R.Min.X) / FMath::Max(1, D.GetScreen().X - R.Width()), double(R.Min.Y) / FMath::Max(1, D.GetScreen().Y - R.Height()));
	};
	const FVector2D ShareA = Share(A), ShareB = Share(B);

	// A step change: the windows are rebuilt at 140%; place (share of the room left), pin, section and page stay.
	PersonalUIScale::SetTestStep(140);
	D.SetScreen(FIntPoint(Css(float(ScreenCss.X), 140), Css(float(ScreenCss.Y), 140)), 140);
	TestTrue(TEXT("140%: Menu1's place kept (share of the room left)"), Share(A).Equals(ShareA, 0.01));
	TestTrue(TEXT("140%: Menu2's place kept"), Share(B).Equals(ShareB, 0.01));
	TestTrue(TEXT("140%: Menu2 still pinned"), PersonalUIMenu::IsPinned(B));
	TestTrue(TEXT("140%: Menu1 still on Community, Fellowship"), PersonalUIMenu::SectionOf(A) == Section(TEXT("Community")) && PersonalUIMenu::PageOf(A) == 1);
	TestTrue(TEXT("140%: Menu2 still on Settings, Chat"), PersonalUIMenu::SectionOf(B) == Section(TEXT("Settings")) && PersonalUIMenu::PageOf(B) == 2);
	TestEqual(TEXT("140%: 880 css px wide"), D.Rect(A).Width(), Css(872.f, 140) + 2 * PersonalUISizes::Px(ESize::FrameThin, 140));
	const TSharedPtr<SPersonalUIMenuWindow> WA = PersonalUIMenu::FindWidget(A);
	TestTrue(TEXT("140%: rebuilt with the page row on Fellowship"), WA && WA->GetPageTabs() && WA->GetPageTabs()->GetSelected() == 1 && WA->GetSectionTabs()->GetSelected() == Section(TEXT("Community")));

	// The file: one entry per window id.
	FString Text;
	TSharedPtr<FJsonObject> Json;
	const TSharedPtr<FJsonObject>* Windows = nullptr;
	TestTrue(TEXT("The save file reads"), FFileHelper::LoadFileToString(Text, *Fixture.Path) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) && Json
		&& Json->TryGetObjectField(TEXT("windows"), Windows));
	if (Windows)
	{
		TestTrue(TEXT("Menu1 saved"), (*Windows)->HasField(TEXT("Menu1")));
		TestTrue(TEXT("Menu2 saved, pinned"), (*Windows)->HasField(TEXT("Menu2")) && (*Windows)->GetObjectField(TEXT("Menu2"))->GetBoolField(TEXT("pinned")));
	}

	// Closed, and the section and page are forgotten; opened again by a key at its saved place, on the key's section.
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUIWindows::SetSavePathForTests(Fixture.Path);
	PersonalUIScale::SetTestStep(80);
	D.SetScreen(FIntPoint(Css(float(ScreenCss.X), 80), Css(float(ScreenCss.Y), 80)), 80);
	FPersonalNewInterface::OpenSection(TEXT("Spells"));
	TestEqual(TEXT("80%, read again from the file: Menu1 opens"), PersonalUIMenu::FrontWindow(), A);
	TestTrue(TEXT("80%: at its saved place"), Share(A).Equals(ShareA, 0.01));
	TestEqual(TEXT("80%: on the key's section"), PersonalUIMenu::SectionOf(A), Section(TEXT("Spells")));
	const FString Again = PersonalUIMenu::OpenNew(Section(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
	TestEqual(TEXT("80%: Menu2 opens pinned, as saved"), Again, B);
	TestTrue(TEXT("80%: Menu2 pinned"), PersonalUIMenu::IsPinned(B));

	// 2026-11-28: a window saved with the full frame (its inside 868 by 688 css px, the Backpack three rows taller) keeps its outer
	// rectangle with the thin frame: the same size and place at 100%, within the frames' rounding at the other steps.
	PersonalUIMenu::CloseAll(TEXT("test"));
	const FString OldPath = FPaths::GetPath(Fixture.Path) / TEXT("SaveFullFrame.json");
	const float RowCss = float(PersonalUIBackpack::RowStepPx(100));
	FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"windows\": {\"Menu1\": {\"w\": 868, \"h\": %.0f, \"x\": 0.25, \"y\": 0.5, \"pinned\": false}}}"),
		688.f + 3.f * RowCss), *OldPath);
	PersonalUIWindows::SetSavePathForTests(OldPath);
	TArray<FString> OldFrame;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		D.SetScreen(FIntPoint(Css(float(ScreenCss.X), Step), Css(float(ScreenCss.Y), Step)), Step);
		const FString Id = PersonalUIMenu::OpenNew(Section(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
		const FIntRect Now = D.Rect(Id);
		// As the full frame drew it: the inside 688 css px and three rows, the 6 css px frame, at a quarter and a half of the room.
		const int32 Row = PersonalUIBackpack::RowStepPx(Step);
		const FIntPoint OldSize(Css(868.f, Step) + 2 * PersonalUISizes::Px(ESize::FrameFull, Step), Css(688.f, Step) + 3 * Row + 2 * PersonalUISizes::Px(ESize::FrameFull, Step));
		const FIntPoint OldAt(FMath::RoundToInt(0.25 * (D.GetScreen().X - OldSize.X)), FMath::RoundToInt(0.5 * (D.GetScreen().Y - OldSize.Y)));
		const FIntRect Old(OldAt, OldAt + OldSize);
		const int32 Off = FMath::Max(FMath::Max(FMath::Abs(Now.Min.X - Old.Min.X), FMath::Abs(Now.Min.Y - Old.Min.Y)), FMath::Max(FMath::Abs(Now.Max.X - Old.Max.X), FMath::Abs(Now.Max.Y - Old.Max.Y)));
		const FString Line = FString::Printf(TEXT("%d%%: saved with the full frame: now %d,%d %dx%d, then %d,%d %dx%d (largest edge off %d px)"), Step, Now.Min.X, Now.Min.Y, Now.Width(), Now.Height(),
			Old.Min.X, Old.Min.Y, Old.Width(), Old.Height(), Off);
		OldFrame.Add(Line);
		AddInfo(Line);
		if (Step == 100)
		{
			TestEqual(TEXT("100%: a window saved with the full frame keeps its outer rectangle"), Now, Old);
		}
		else
		{
			TestTrue(Line, Off <= 2);
		}
		PersonalUIMenu::CloseAll(TEXT("test"));
	}
	return true;
}

// The retail pages taken over (the inventory, stage D5; the skill panel, stage E1): with the new interface on they never open; off, as before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowRetailPanelTest, "ACE.Personal.UI.MenuWindow.RetailPanel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowRetailPanelTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	FMenuFixture Fixture(TEXT("RetailPanel.json"));
	FreshDesk(100);
	auto* GI = NewObject<UGameInstance>();
	auto* Dat = NewObject<UACEDatSubsystem>(GI);
	if (!TestTrue(TEXT("Retail DAT files"), Dat->LoadDatDirectory(ACETestDatDirectory())))
	{
		return false;
	}
	auto* Resources = NewObject<UACEUIResourceResolver>();
	Resources->Initialize(Dat);
	auto* Manager = NewObject<UACEUIElementManager>();
	Manager->Initialize();
	auto* Layout = NewObject<UACEUILayoutResolver>();
	Layout->Initialize(Dat, Manager);
	if (!TestTrue(TEXT("Gameplay layout"), Layout->LoadLayout(0x21000005)))
	{
		return false;
	}
	auto* Canvas = NewObject<UACEUICanvasWidget>();
	Canvas->Initialize();
	Canvas->InitializeCanvas(Manager);
	Canvas->SetResourceResolver(Resources);
	const TSharedRef<SWidget> CanvasSlate = Canvas->TakeWidget();
	auto* Client = NewObject<UACEClientSubsystem>(GI);
	auto* Binder = NewObject<UACEUIGameplayBinder>();
	Binder->Initialize(Client, Manager, Canvas, nullptr);
	Canvas->SetGameplayBinder(Binder);
	ON_SCOPE_EXIT { Binder->Shutdown(); Canvas->SetGameplayBinder(nullptr); Manager->Shutdown(); Dat->Deinitialize(); };
	auto Visible = [&](const TCHAR* Name)
	{
		const TSharedPtr<FACEUIElement> Element = Manager->FindElementByName(Name);
		return Element.IsValid() && Element->bVisible;
	};
	const TCHAR* Panel = TEXT("RootGameplay_FloatyPanel_Field");

	FPersonalNewInterface::SetActive(true);
	FPersonalNewInterface::OpenSection(TEXT("Backpack"));
	FPersonalNewInterface::OpenSection(TEXT("Character"));
	TestEqual(TEXT("A main menu window is open"), PersonalUIMenu::OpenWindows().Num(), 1);
	// Stage D5: the retail inventory page is taken over; stage E1: the skill panel (Attributes, Skills, Titles) too, and (1b)
	// Character Information (the burden indicator's page), which opens nothing.
	TestEqual(TEXT("Nine retail pages are taken over: the inventory, the skill panel, Character Information, (stage E2) the spell panel, (stage E3) the Quests panel and the book window and (stage E4) the social panel, (stage E5) the options panel, (map build 2) the World panel"), FPersonalNewInterface::NumTakeovers(), 9);
	const int32 BackpackSection = PersonalUIMenu::FindSection(TEXT("Backpack"));
	auto BackpackShows = [&] { return !PersonalUIMenu::FindShowing(BackpackSection, INDEX_NONE).IsEmpty(); };
	Binder->ToggleGameplayPanel(TEXT("InventoryPanel_Field"), TEXT(""));
	TestFalse(TEXT("The inventory key: the retail panel stays closed"), Visible(Panel) && Visible(TEXT("InventoryPanel_Field")));
	TestTrue(TEXT("The inventory key: the new Backpack shows"), BackpackShows());
	Binder->ToggleGameplayPanel(TEXT("InventoryPanel_Field"), TEXT(""));
	TestFalse(TEXT("The inventory key again: the Backpack closes"), BackpackShows());
	// The toolbar's backpack button and using the main backpack go through ShowPanelPage: they open the Backpack.
	Binder->OpenGameplayPanel(TEXT("InventoryPanel_Field"));
	TestFalse(TEXT("ShowPanelPage: the retail panel stays closed"), Visible(Panel) && Visible(TEXT("InventoryPanel_Field")));
	TestTrue(TEXT("ShowPanelPage: the new Backpack shows"), BackpackShows());
	// Stage D5 1b: a side pack used: retail sets its page's pack before it opens the page; the takeover opens that pack's block and
	// sets retail's pack back to 0, so the key and the toolbar's button carry no pack later.
	{
		PersonalUIBackpack::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIMenu/UsedPack.json"));
		FPersonalUIBackpackSnapshot S;
		S.bValid = true;
		S.Server = TEXT("Test Server");
		S.Character = TEXT("Tester");
		S.PlayerGuid = 0x50000001;
		FPersonalUIBackpackPack& Main = S.Packs.AddDefaulted_GetRef();
		Main.Guid = 0x50000001;
		Main.bMain = true;
		Main.Name = TEXT("Backpack");
		Main.Slots = 102;
		FPersonalUIBackpackPack& Side = S.Packs.AddDefaulted_GetRef();
		Side.Guid = 0x80000101;
		Side.Name = TEXT("Sack");
		Side.Slots = 24;
		S.Worn.SetNum(PersonalUIBackpack::Places().Num());
		PersonalUIBackpack::SetSnapshotForTests(&S);
		ON_SCOPE_EXIT { PersonalUIBackpack::SetSnapshotForTests(nullptr); PersonalUIBackpack::SetSavePathForTests(FString()); };
		TestFalse(TEXT("Used pack: its block closed before"), PersonalUIBackpack::OpenPacks().IsOpen(Side));
		FPersonalNewInterface::SetRetailPackForTests(Binder, Side.Guid);
		Binder->OpenGameplayPanel(TEXT("InventoryPanel_Field"));
		TestTrue(TEXT("Used pack: its block opens"), PersonalUIBackpack::OpenPacks().IsOpen(Side));
		TestEqual(TEXT("Used pack: retail's page pack set back to 0"), FPersonalNewInterface::GetRetailPackForTests(Binder), 0);
		PersonalUIBackpack::SetPackOpen(Side.Guid, false);
		Binder->OpenGameplayPanel(TEXT("InventoryPanel_Field"));
		TestFalse(TEXT("Used pack: the toolbar's button afterwards opens no block"), PersonalUIBackpack::OpenPacks().IsOpen(Side));
		TestFalse(TEXT("Used pack: the retail panel stays closed"), Visible(Panel) && Visible(TEXT("InventoryPanel_Field")));
	}
	struct FPageAction
	{
		const TCHAR* Page;
		const TCHAR* Tab;
	};
	// Stage E1: the skill panel's pages open the Character section instead (ACE.Personal.UI.Character.Takeover has the rest).
	for (const FPageAction& Each : {FPageAction{TEXT("SkillManagementPanel_Field"), TEXT("SkillPage")}, FPageAction{TEXT("SkillManagementPanel_Field"), TEXT("AttributePage")}})
	{
		const int32 Before = PersonalUIMenu::OpenWindows().Num();
		Binder->ToggleGameplayPanel(Each.Page, Each.Tab);
		TestFalse(FString::Printf(TEXT("%s %s: the retail panel stays closed"), Each.Page, Each.Tab), Visible(Panel) && Visible(Each.Page));
		TestEqual(FString::Printf(TEXT("%s %s: the Character section shows"), Each.Page, Each.Tab), PersonalUIMenu::SectionOf(PersonalUIMenu::FrontWindow()), PersonalUIMenu::FindSection(TEXT("Character")));
		Binder->ToggleGameplayPanel(Each.Page, Each.Tab);
		TestTrue(FString::Printf(TEXT("%s %s: and closes"), Each.Page, Each.Tab), PersonalUIMenu::OpenWindows().Num() <= Before);
	}
	const int32 WindowsBefore = PersonalUIMenu::OpenWindows().Num();
	// Stage E5: retail's Escape (no selection, nothing open) opens Settings on Game Play instead of the retail options panel.
	Binder->HandleEscape();
	TestFalse(TEXT("Retail Escape: the retail options stay closed"), Visible(Panel) && Visible(TEXT("OptionsPanel_Field")));
	TestTrue(TEXT("Retail Escape: Settings, Game Play shows"), PersonalUIMenu::SectionOf(PersonalUIMenu::FrontWindow()) == PersonalUIMenu::FindSection(TEXT("Settings"))
		&& PersonalUIMenu::PageOf(PersonalUIMenu::FrontWindow()) == 0);
	PersonalUIMenu::Close(PersonalUIMenu::FrontWindow(), TEXT("test"));
	TestEqual(TEXT("The other main menu windows are still open"), PersonalUIMenu::OpenWindows().Num(), WindowsBefore);
	// The Config action: the Settings section's Config page; the retail options stay closed.
	Binder->ToggleGameplayPanel(TEXT("OptionsPanel_Field"), TEXT("ConfigPage"));
	TestFalse(TEXT("Config action: the retail options stay closed"), Visible(Panel) && Visible(TEXT("OptionsPanel_Field")));
	TestTrue(TEXT("Config action: Settings, Config shows"), PersonalUIMenu::SectionOf(PersonalUIMenu::FrontWindow()) == PersonalUIMenu::FindSection(TEXT("Settings"))
		&& PersonalUIMenu::PageOf(PersonalUIMenu::FrontWindow()) == 3);
	PersonalUIMenu::Close(PersonalUIMenu::FrontWindow(), TEXT("test"));
	// With the new interface off, the inventory is retail's as before.
	FPersonalNewInterface::SetActive(false);
	Binder->ToggleGameplayPanel(TEXT("InventoryPanel_Field"), TEXT(""));
	TestTrue(TEXT("New interface off: the retail inventory opens"), Visible(Panel) && Visible(TEXT("InventoryPanel_Field")));
	Binder->ToggleGameplayPanel(TEXT("InventoryPanel_Field"), TEXT(""));
	TestFalse(TEXT("New interface off: and closes"), Visible(Panel));
	Binder->ToggleGameplayPanel(TEXT("SkillManagementPanel_Field"), TEXT("SkillPage"));
	TestTrue(TEXT("New interface off: the retail skill panel opens"), Visible(Panel) && Visible(TEXT("SkillManagementPanel_Field")));
	Binder->ToggleGameplayPanel(TEXT("SkillManagementPanel_Field"), TEXT("SkillPage"));
	TestFalse(TEXT("New interface off: and closes"), Visible(Panel));
	return true;
}

// Pictures at every step: each section, pinned and pinned with Quick-show for Backpack and Community, against the palette's
// references (rects.json measurements and pixels, strict at 100%), and the tab labels' capitals centered within half a pixel.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowPicturesTest, "ACE.Personal.UI.MenuWindow.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FMenuFixture Fixture(TEXT("Pictures.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	// The shell against the D1 references (an empty page); the Backpack page itself is ACE.Personal.UI.Backpack.Pictures.
	PersonalUIBackpack::SetEmptyPagesForTests(true);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetEmptyPagesForTests(false); };
	const FString Out = PictureDir() / TEXT("Menu");
	TArray<FString> Summary, Centering, Colors, PinnedLines, Strips;
	Strips.Add(TEXT("Pinned, the strip between the page and the line (5 css px): under the page black; at the left and right the fade of the page's row beside it | step | client | reference"));
	Colors.Add(TEXT("Ground color over the middle of the page (R, G, B means) | step | client | reference | largest channel difference"));
	PinnedLines.Add(TEXT("Pinned line (thin-line 144,120,84), the middle of each side | step | left, right, top, bottom, and the black outside the left | the pinned window on the bottom left of the screen: first column, last row"));
	TSharedPtr<FJsonObject> Rects;
	{
		FString RectsText;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(RectsText, *(ThemeDir() / TEXT("Reference/menu_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(RectsText), Rects))
		{
			AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/menu_rects.json) are not on this computer: pictures only."));
			Rects.Reset();
		}
	}
	Summary.Add(TEXT("Picture | step | worst rect (px, element) | pixels outside the labels: mean, share > 24 | client, reference size"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		// One screen in css px; the window at 100, 150 css px; each picture cropped to the window (or the pinned page) with 48 css px
		// around it, as the references are drawn.
		const FIntPoint Screen = FreshDesk(Step, FVector2D(1200.0, 1000.0));
		const int32 M = Css(48.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		struct FShot
		{
			FString Name;
			int32 Section;
			bool bPinned;
			bool bQuickShow;
		};
		TArray<FShot> Shots;
		for (int32 S = 0; S < PersonalUIMenu::Sections().Num(); ++S)
		{
			Shots.Add({FString(TEXT("Menu_")) + PersonalUIMenu::SectionName(S), S, false, false});
		}
		for (const TCHAR* Name : {TEXT("Backpack"), TEXT("Community")})
		{
			Shots.Add({FString::Printf(TEXT("Menu_%s_Pinned"), Name), Section(Name), true, false});
			Shots.Add({FString::Printf(TEXT("Menu_%s_PinnedQuickshow"), Name), Section(Name), true, true});
		}
		for (const FShot& Shot : Shots)
		{
			const FString Where = FString::Printf(TEXT("%s at %d%%"), *Shot.Name, Step);
			// The references show each section on its first page.
			const FString Id = PersonalUIMenu::OpenNew(Shot.Section, PersonalUIMenu::NumPages(Shot.Section) ? 0 : INDEX_NONE, FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
			D.Options.bQuickShow = false;
			Render(Root, Screen);
			const TSharedPtr<SPersonalUIMenuWindow> W = PersonalUIMenu::FindWidget(Id);
			const FIntRect PageOpen = RectOf(W->GetPage());
			if (Shot.bPinned)
			{
				PersonalUIMenu::SetPinned(Id, true);
				D.Options.bQuickShow = Shot.bQuickShow;
			}
			const FPicture Picture = Render(Root, Screen);
			// Pinned: what the pinned window shows (the window's width, from the line on the row above the page to its bottom); with
			// Quick-show held the whole window, as when not pinned.
			const bool bPinnedLook = Shot.bPinned && !Shot.bQuickShow;
			const FIntRect WindowRect = bPinnedLook ? D.PinnedRect(Id) : D.Rect(Id);
			if (Shot.bPinned)
			{
				TestEqual(Where + TEXT(": the page has not moved"), RectOf(W->GetPage()), PageOpen);
				TestEqual(Where + TEXT(": the chrome shows only with Quick-show held"), D.IsChromeShown(Id), Shot.bQuickShow);
			}
			if (Shot.bPinned && Shot.bQuickShow)
			{
				TestTrue(Where + TEXT(": Pin shows on, in the section row"), W->GetPinButton()->GetBrushName() == SPersonalUIWindowButton::BrushName(EPersonalUIWindowButton::Pin, EPersonalUIPressLook::Ready, true));
			}
			if (bPinnedLook)
			{
				// The line: thin-line (#907854) on the pinned window's outermost pixels, 1 css px black (.85) outside it. Then the
				// window moved to the screen's bottom left: the line on the screen's first column and last row.
				const int32 MidX = WindowRect.Min.X + WindowRect.Width() / 2, MidY = WindowRect.Min.Y + WindowRect.Height() / 2;
				const FColor Left = Picture.At(WindowRect.Min.X, MidY), Right = Picture.At(WindowRect.Max.X - 1, MidY);
				const FColor Top = Picture.At(MidX, WindowRect.Min.Y), Bottom = Picture.At(MidX, WindowRect.Max.Y - 1);
				const FColor Outside = Picture.At(WindowRect.Min.X - 1, MidY);
				const FIntRect Before = D.Rect(Id);
				D.MoveTo(Id, FIntPoint(-9000, 9000));
				const FPicture Corner = Render(Root, Screen);
				const FColor FirstColumn = Corner.At(0, Screen.Y - WindowRect.Height() / 2), LastRow = Corner.At(WindowRect.Width() / 2, Screen.Y - 1);
				if (Shot.Section == Section(TEXT("Community")))
				{
					const int32 Side = Css(240.f, Step);
					SavePng(Out / FString::Printf(TEXT("%d/%s_BottomLeft.png"), Step, *Shot.Name), Crop(Corner, FIntRect(0, Screen.Y - Side, Side * 2, Screen.Y)));
				}
				TestEqual(Where + TEXT(": at the screen's bottom left, the pinned window starts on the first column"), D.PinnedRect(Id).Min.X, 0);
				TestEqual(Where + TEXT(": at the screen's bottom left, the pinned window ends on the last row"), D.PinnedRect(Id).Max.Y, Screen.Y);
				D.MoveTo(Id, Before.Min);
				// Painted again where the picture was taken, so the widgets' places below are the picture's.
				Render(Root, Screen);
				auto IsLine = [](const FColor& C) { return FMath::Abs(C.R - 0x90) <= 2 && FMath::Abs(C.G - 0x78) <= 2 && FMath::Abs(C.B - 0x54) <= 2; };
				auto Rgb = [](const FColor& C) { return FString::Printf(TEXT("%d,%d,%d"), C.R, C.G, C.B); };
				PinnedLines.Add(FString::Printf(TEXT("%s | %d | %s; %s; %s; %s; outside %s | %s; %s"), *Shot.Name, Step, *Rgb(Left), *Rgb(Right), *Rgb(Top), *Rgb(Bottom), *Rgb(Outside),
					*Rgb(FirstColumn), *Rgb(LastRow)));
				AddInfo(PinnedLines.Last());
				TestTrue(Where + TEXT(": the line is thin-line on the pinned window's left, right, top and bottom pixels (") + PinnedLines.Last() + TEXT(")"),
					IsLine(Left) && IsLine(Right) && IsLine(Top) && IsLine(Bottom));
				// rgba(0,0,0,.85) over the #303034 ground: 7,7,8.
				TestTrue(Where + TEXT(": 1 css px black (.85) outside the line"), Outside.R <= 10 && Outside.G <= 10 && Outside.B <= 11);
				TestTrue(Where + TEXT(": flush at the screen's bottom left: the line on the screen's first column and last row"), IsLine(FirstColumn) && IsLine(LastRow));

				// The strip between the page and the line (2026-11-26): the fade runs out to the line. Under the page black; at the
				// left and right each row as the page's row beside it (so black where the page is faded to black, and no lighter or
				// darker than the page over its whole height).
				// 2026-11-28: 3 css px with the thin frame (was 5 with the full frame): the frame less the line, in whole pixels.
				const int32 Side = D.FramePx(Id) - D.PinnedLinePx();
				TestEqual(Where + TEXT(": the strip is 3 css px (the thin frame less the line)"), Side, PersonalUISizes::Px(ESize::FrameThin, Step) - PersonalUISizes::Px(ESize::Outline, Step));
				TestTrue(Where + TEXT(": the strip within a pixel of 3 css px"), FMath::Abs(Side - 3.0 * Step / 100.0) <= 1.0);
				const FStrip Strip = MeasureStrip(Picture, PageOpen, Side);
				Strips.Add(FString::Printf(TEXT("%s | %d | client: %s"), *Shot.Name, Step, *Strip.ToString()));
				AddInfo(Strips.Last());
				TestTrue(Where + FString::Printf(TEXT(": the %d px under the page are black, within 1 level (largest %d)"), Side, Strip.BottomMax), Strip.BottomMax <= 1);
				for (int32 S = 0; S < 2; ++S)
				{
					const TCHAR* Which = S == 0 ? TEXT("left") : TEXT("right");
					TestTrue(Where + FString::Printf(TEXT(": at the %s, where the page's row is black the strip is black (%d of %d rows are not)"), Which, Strip.BlackRowsOff[S], Strip.BlackRows[S]),
						Strip.BlackRows[S] > 0 && Strip.BlackRowsOff[S] == 0);
					TestTrue(Where + FString::Printf(TEXT(": at the %s, the strip has the page's value beside it (strip less page %+.2f levels over the page's height)"), Which, Strip.SideBias[S]),
						FMath::Abs(Strip.SideBias[S]) <= 3.0);
				}
			}
			const FIntPoint Origin = WindowRect.Min - FIntPoint(M, M);
			const FPicture Client = Crop(Picture, FIntRect(Origin, WindowRect.Max + FIntPoint(M, M)));
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, *Shot.Name);
			SavePng(Base + TEXT(".png"), Client);

			// The pieces' places, from the picture's top left.
			TArray<TPair<FString, FIntRect>> Pieces;
			auto Add = [&](const FString& Key, const FIntRect& R) { Pieces.Add({Key, FIntRect(R.Min - Origin, R.Max - Origin)}); };
			Add(TEXT("window"), WindowRect);
			Add(TEXT("body"), RectOf(W->GetPage()));
			TArray<FIntRect> LabelAreas;
			if (!bPinnedLook)
			{
				Add(TEXT("section_row"), RectOf(W->GetSectionRow()));
				const int32 In = Css(4.f, Step);
				auto AddTabs = [&](const TSharedPtr<SPersonalUITabs>& Tabs, const TCHAR* TabsKey, const TCHAR* TextKey)
				{
					if (!Tabs)
					{
						return;
					}
					for (int32 I = 0; I < Tabs->GetTabs().Num(); ++I)
					{
						const FIntRect Tab = RectOf(Tabs->GetTabs()[I]);
						Add(FString::Printf(TEXT("%s %d"), TabsKey, I + 1), Tab);
						// The label's span: 4 css px in from the tab's sides and top, down to the row's line.
						const FIntRect Text(Tab.Min.X + In, Tab.Min.Y + In, Tab.Max.X - In, Tab.Max.Y);
						Add(FString::Printf(TEXT("%s %d"), TextKey, I + 1), Text);
						LabelAreas.Add(FIntRect(Text.Min - Origin, Text.Max - Origin));
					}
				};
				AddTabs(W->GetSectionTabs(), TEXT("section_tabs"), TEXT("section_text"));
				if (W->GetPageTabs())
				{
					Add(TEXT("page_row"), RectOf(W->GetPageRow()));
				}
				AddTabs(W->GetPageTabs(), TEXT("page_tabs"), TEXT("page_text"));
				Add(TEXT("winbtns 1"), RectOf(W->GetPinButton()));
				Add(TEXT("winbtns 2"), RectOf(W->GetCloseButton()));
			}

			// Long check fixes (plan 46, after section 74): the client picture's pieces, in menu_rects.json's form (x, y, width, height from
			// the picture's top left), beside it, for a reference taken again from the client's picture.
			{
				const TSharedRef<FJsonObject> Mine = MakeShared<FJsonObject>();
				Mine->SetArrayField(TEXT("canvas"), {MakeShared<FJsonValueNumber>(0), MakeShared<FJsonValueNumber>(0), MakeShared<FJsonValueNumber>(Client.W), MakeShared<FJsonValueNumber>(Client.H)});
				for (const TPair<FString, FIntRect>& Piece : Pieces)
				{
					FString Key = Piece.Key, Index;
					const bool bList = Piece.Key.Split(TEXT(" "), &Key, &Index) || Key == TEXT("section_row") || Key == TEXT("page_row");
					const FIntRect& R = Piece.Value;
					TArray<TSharedPtr<FJsonValue>> Box = {MakeShared<FJsonValueNumber>(R.Min.X), MakeShared<FJsonValueNumber>(R.Min.Y), MakeShared<FJsonValueNumber>(R.Width()), MakeShared<FJsonValueNumber>(R.Height())};
					if (!bList)
					{
						Mine->SetArrayField(Key, Box);
						continue;
					}
					TArray<TSharedPtr<FJsonValue>> List = Mine->HasField(Key) ? Mine->GetArrayField(Key) : TArray<TSharedPtr<FJsonValue>>();
					List.Add(MakeShared<FJsonValueArray>(Box));
					Mine->SetArrayField(Key, List);
				}
				FString Text;
				FJsonSerializer::Serialize(Mine, TJsonWriterFactory<>::Create(&Text));
				FFileHelper::SaveStringToFile(Text, *(Base + TEXT("_rects.json")));
			}

			FPicture Reference;
			const TSharedPtr<FJsonObject>* StepObject = nullptr;
			const TSharedPtr<FJsonObject>* PictureObject = nullptr;
			// The two pinned pictures also at 100%.
			if (PersonalUIWholePicture::Compared(Step) || bPinnedLook)
			{
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Base);
			}
			if (PersonalUIWholePicture::At(Step))
			{
				// Plan 48 fixes: no palette rectangles at this step.
			}
			else if (!Rects || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, *Shot.Name), Reference)
				|| !Rects->TryGetObjectField(FString::FromInt(Step), StepObject) || !(*StepObject)->TryGetObjectField(Shot.Name, PictureObject))
			{
				AddInfo(Where + TEXT(": no reference"));
			}
			else
			{
				SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
				double Worst = 0.0;
				FString WorstPiece;
				for (const TPair<FString, FIntRect>& Piece : Pieces)
				{
					FString Key = Piece.Key, Index;
					int32 N = 0;
					if (Piece.Key.Split(TEXT(" "), &Key, &Index))
					{
						N = FCString::Atoi(*Index) - 1;
					}
					const TArray<FRefRect> Ref = RefRects(*PictureObject, *Key);
					if (!TestTrue(Where + TEXT(": the reference has ") + Piece.Key, Ref.IsValidIndex(N)))
					{
						continue;
					}
					const FIntRect& C = Piece.Value;
					const FRefRect& R = Ref[N];
					const double Diffs[] = {C.Min.X - R.X, C.Min.Y - R.Y, C.Width() - R.W, C.Height() - R.H};
					double Largest = 0.0;
					for (const double V : Diffs)
					{
						Largest = FMath::Max(Largest, FMath::Abs(V));
					}
					if (Largest > Worst)
					{
						Worst = Largest;
						WorstPiece = Piece.Key;
					}
					const FString Text = FString::Printf(TEXT("%s: %s within 2 px (client %d,%d %dx%d, reference %.1f,%.1f %.1fx%.1f)"), *Where, *Piece.Key,
						C.Min.X, C.Min.Y, C.Width(), C.Height(), R.X, R.Y, R.W, R.H);
					TestTrue(Text, Largest <= 2.0);
				}
				for (const TCHAR* Key : {TEXT("section_tabs"), TEXT("page_tabs"), TEXT("winbtns")})
				{
					int32 Count = 0;
					for (const TPair<FString, FIntRect>& Piece : Pieces)
					{
						Count += Piece.Key.StartsWith(FString(Key) + TEXT(" ")) ? 1 : 0;
					}
					TestEqual(Where + TEXT(": number of ") + Key, Count, RefRects(*PictureObject, Key).Num());
				}
				// Pixels, the labels left out (their text is drawn by different font engines).
				double Sum = 0;
				int64 Count = 0, Over = 0;
				for (int32 Y = 0; Y < FMath::Min(Client.H, Reference.H); ++Y)
				{
					for (int32 X = 0; X < FMath::Min(Client.W, Reference.W); ++X)
					{
						const FIntPoint P(X, Y);
						if (LabelAreas.ContainsByPredicate([&P](const FIntRect& L) { return FIntRect(L.Min - FIntPoint(2, 2), L.Max + FIntPoint(2, 2)).Contains(P); }))
						{
							continue;
						}
						const FColor A = Client.At(X, Y), B = Reference.At(X, Y);
						const int32 DR = FMath::Abs(A.R - B.R), DG = FMath::Abs(A.G - B.G), DB = FMath::Abs(A.B - B.B);
						Sum += (DR + DG + DB) / 3.0;
						++Count;
						Over += FMath::Max3(DR, DG, DB) > 24 ? 1 : 0;
					}
				}
				const double Mean = Count ? Sum / Count : 0.0, Share = Count ? double(Over) / Count : 0.0;
				Summary.Add(FString::Printf(TEXT("%s | %d | %.1f (%s) | %.2f, %.2f%% | %dx%d, %dx%d"), *Shot.Name, Step, Worst, *WorstPiece, Mean, Share * 100.0,
					Client.W, Client.H, Reference.W, Reference.H));
				AddInfo(Summary.Last());
				TestTrue(FString::Printf(TEXT("%s: the client's size is the reference's"), *Where), Client.W == Reference.W && Client.H == Reference.H);
				// 2026-11-27 (gvbz): a pinned window draws its stone and grain where the unpinned window draws them (also checked against the
				// unpinned window in MenuWindow.PinnedBackground). Its references are the client's own pictures, so its pixels have limits too.
				TestTrue(FString::Printf(TEXT("%s: pixels match the reference (mean %.2f, share > 24 %.2f%%)"), *Where, Mean, Share * 100.0), Mean <= 1.0 && Share <= 0.005);

				// The ground's color: the mean of each channel over the middle of the page (its middle half), each picture over its own
				// page. Within 1 level.
				const TArray<FRefRect> RefBody = RefRects(*PictureObject, TEXT("body"));
				if (TestTrue(Where + TEXT(": the reference has a body"), RefBody.Num() == 1))
				{
					const FIntRect ClientPage(RectOf(W->GetPage()).Min - Origin, RectOf(W->GetPage()).Max - Origin);
					const FIntRect RefPage(FMath::RoundToInt(RefBody[0].X), FMath::RoundToInt(RefBody[0].Y),
						FMath::RoundToInt(RefBody[0].X + RefBody[0].W), FMath::RoundToInt(RefBody[0].Y + RefBody[0].H));
					if (bPinnedLook)
					{
						// The same strip in the reference (on whole pixels only at 100%), and the client's strip against it.
						const int32 Side = D.FramePx(Id) - D.PinnedLinePx();
						const FStrip RefStrip = MeasureStrip(Reference, RefPage, Side);
						double StripSum = 0.0;
						int64 StripCount = 0;
						for (int32 Y = ClientPage.Min.Y; Y < ClientPage.Max.Y + Side; ++Y)
						{
							for (int32 X = ClientPage.Min.X - Side; X < ClientPage.Max.X + Side; ++X)
							{
								if (ClientPage.Contains(FIntPoint(X, Y)))
								{
									continue;
								}
								const FColor A = Client.At(X, Y), B = Reference.At(X, Y);
								StripSum += (FMath::Abs(A.R - B.R) + FMath::Abs(A.G - B.G) + FMath::Abs(A.B - B.B)) / 3.0;
								++StripCount;
							}
						}
						const double StripMean = StripCount ? StripSum / StripCount : 0.0;
						Strips.Add(FString::Printf(TEXT("%s | %d | reference: %s | client against reference over the strip: mean %.2f"), *Shot.Name, Step, *RefStrip.ToString(), StripMean));
						AddInfo(Strips.Last());
						TestTrue(FString::Printf(TEXT("%s: the strip's pixels match the reference (mean %.2f)"), *Where, StripMean), StripMean <= 1.0);
					}
					const PersonalUIGroundCheck::FMean Ours = PersonalUIGroundCheck::Mean(Client, PersonalUIGroundCheck::MiddleHalf(ClientPage));
					const PersonalUIGroundCheck::FMean Theirs = PersonalUIGroundCheck::Mean(Reference, PersonalUIGroundCheck::MiddleHalf(RefPage));
					const double Largest = Ours.LargestDiff(Theirs);
					Colors.Add(FString::Printf(TEXT("%s | %d | client %s | reference %s | largest %.2f"), *Shot.Name, Step, *Ours.ToString(), *Theirs.ToString(), Largest));
					AddInfo(Colors.Last());
					TestTrue(FString::Printf(TEXT("%s: the ground's color over the middle of the page within 1 level of the reference (client %s, reference %s)"),
						*Where, *Ours.ToString(), *Theirs.ToString()), Largest <= 1.0);
				}
			}
			D.Options.bQuickShow = false;
			PersonalUIMenu::Close(Id, TEXT("test"));
			PersonalUIWindows::Forget(Id);
		}

		// The labels' capitals centered in their tabs: every tab labeled HHHH, measured on the drawn glyphs (stage B's rule).
		PersonalUIMenu::SetTestLabelForTests(TEXT("HHHH"));
		const FSlateFontInfo Font = PersonalUIFonts::Font(PersonalUIFonts::Section());
		const float CapHalf = PersonalUITextCenter::CapHeightPx(Font, Step) / 2.f;
		double WorstMeasured = 0.0, WorstRule = 0.0;
		int32 Measured = 0;
		for (int32 S = 0; S < PersonalUIMenu::Sections().Num(); ++S)
		{
			const FString Id = PersonalUIMenu::OpenNew(S, INDEX_NONE, FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
			const FPicture Picture = Render(Root, Screen);
			if (S == 1)
			{
				SavePng(Out / FString::Printf(TEXT("%d/Menu_HHHH.png"), Step), Crop(Picture, FIntRect(D.Rect(Id).Min - FIntPoint(M, M), D.Rect(Id).Max + FIntPoint(M, M))));
			}
			const TSharedPtr<SPersonalUIMenuWindow> W = PersonalUIMenu::FindWidget(Id);
			for (const bool bSection : {true, false})
			{
				const TSharedPtr<SPersonalUITabs> Tabs = bSection ? W->GetSectionTabs() : W->GetPageTabs();
				// The section row is the same in every section: measured once.
				if (!Tabs || (bSection && S != 0))
				{
					continue;
				}
				const PersonalUIFrame::FSpan Inside = SPersonalUITab::InsidePx(bSection, Step);
				for (int32 I = 0; I < Tabs->GetTabs().Num(); ++I)
				{
					const FIntRect Tab = RectOf(Tabs->GetTabs()[I]);
					const FString Where = FString::Printf(TEXT("%d%% %s %s tab %d%s"), Step, *PersonalUIMenu::SectionName(S), bSection ? TEXT("section") : TEXT("page"), I + 1,
						Tabs->GetSelected() == I ? TEXT(" (selected)") : TEXT(""));
					const FCaps Caps = MeasureCaps(Picture, FIntRect(Tab.Min.X + Css(11.f, Step), Tab.Min.Y, Tab.Max.X - Css(11.f, Step), Tab.Max.Y));
					if (!TestTrue(Where + TEXT(": capitals found"), Caps.bFound))
					{
						continue;
					}
					const double Expected = Tab.Min.Y + double(Inside.Middle());
					const double Offset = Caps.Middle() - Expected;
					const double Rule = Caps.Bottom - CapHalf - Expected;
					TestTrue(FString::Printf(TEXT("%s: drawn capitals' middle %.2f within 0.5 px (and 0.1 of measuring) of the inside's middle %.2f (offset %+.2f)"), *Where, Caps.Middle(), Expected, Offset),
						FMath::Abs(Offset) <= 0.6 + 1e-3);
					TestTrue(FString::Printf(TEXT("%s: capitals over the baseline %.0f, middle %+.2f px from the inside's middle, within 0.5 px"), *Where, Caps.Bottom, Rule),
						FMath::Abs(Rule) <= 0.5 + 1e-3);
					WorstMeasured = FMath::Max(WorstMeasured, FMath::Abs(Offset));
					WorstRule = FMath::Max(WorstRule, FMath::Abs(Rule));
					++Measured;
				}
			}
			PersonalUIMenu::Close(Id, TEXT("test"));
			PersonalUIWindows::Forget(Id);
		}
		PersonalUIMenu::SetTestLabelForTests(FString());
		Centering.Add(FString::Printf(TEXT("%d%%: %d tab labels; largest offset of the drawn capitals %.2f px, of the capitals over the baseline %.2f px"), Step, Measured, WorstMeasured, WorstRule));
		AddInfo(Centering.Last());
	}
	Summary.Add(TEXT(""));
	Summary.Append(Centering);
	Summary.Add(TEXT(""));
	Summary.Append(Colors);
	Summary.Add(TEXT(""));
	Summary.Append(PinnedLines);
	Summary.Add(TEXT(""));
	Summary.Append(Strips);
	FFileHelper::SaveStringToFile(FString::Join(Summary, TEXT("\n")), *(Out / TEXT("Summary.txt")));
	return true;
}
// Stage D5 1d, point 1: what a pinned window draws reaches the rectangle snapping lines up. The pinned main menu window (its line on
// its outermost pixels, PinnedRect) at the screen's left, right and bottom edges: no pixel of the world between it and the edge, at
// every step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowPinnedFlushTest, "ACE.Personal.UI.MenuWindow.PinnedFlush",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowPinnedFlushTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FMenuFixture Fixture(TEXT("PinnedFlush.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIBackpack::SetEmptyPagesForTests(true);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetEmptyPagesForTests(false); };
	const FString Out = PictureDir() / TEXT("MenuPinnedFlush");
	TArray<FString> Summary;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FIntPoint Screen = FreshDesk(Step, FVector2D(1200.0, 1000.0));
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		const int32 Backpack = Section(TEXT("Backpack"));
		const FString Id = PersonalUIMenu::OpenNew(Backpack, PersonalUIMenu::NumPages(Backpack) ? 0 : INDEX_NONE, FString(), TEXT("test"));
		D.Options.bQuickShow = false;
		Render(Root, Screen);
		PersonalUIMenu::SetPinned(Id, true);
		FColor World;
		auto IsWorld = [&World](const FColor& C) { return FMath::Abs(C.R - World.R) <= 2 && FMath::Abs(C.G - World.G) <= 2 && FMath::Abs(C.B - World.B) <= 2; };
		auto Count = [&](const FPicture& P, FIntPoint From, FIntPoint Dir, int32 N, FString& First)
		{
			int32 Found = 0;
			for (int32 K = 0; K < N; ++K)
			{
				const FIntPoint Q = From + Dir * K;
				const FColor C = P.At(Q.X, Q.Y);
				if (IsWorld(C) && Found++ == 0)
				{
					First = FString::Printf(TEXT(" (first at %d,%d: %d,%d,%d)"), Q.X, Q.Y, C.R, C.G, C.B);
				}
			}
			return Found;
		};
		for (const bool bRight : {false, true})
		{
			const FString Where = FString::Printf(TEXT("%d%%, bottom %s"), Step, bRight ? TEXT("right") : TEXT("left"));
			D.MoveTo(Id, FIntPoint(bRight ? 9000 : -9000, 9000));
			Render(Root, Screen);
			const FPicture P = Render(Root, Screen);
			const FIntRect R = D.PinnedRect(Id);
			// The world as drawn, far from the window.
			World = P.At(bRight ? 2 : Screen.X - 3, 2);
			TestTrue(Where + FString::Printf(TEXT(": the pinned window flush (%d,%d-%d,%d)"), R.Min.X, R.Min.Y, R.Max.X, R.Max.Y),
				R.Max.Y == Screen.Y && (bRight ? R.Max.X == Screen.X : R.Min.X == 0));
			FString First;
			const int32 Column = bRight ? Screen.X - 1 : 0;
			const int32 Side = Count(P, FIntPoint(Column, R.Min.Y), FIntPoint(0, 1), R.Height(), First);
			TestEqual(Where + TEXT(": world pixels on the screen's edge column beside the window") + First, Side, 0);
			First.Reset();
			const int32 Bottom = Count(P, FIntPoint(R.Min.X, Screen.Y - 1), FIntPoint(1, 0), R.Width(), First);
			TestEqual(Where + TEXT(": world pixels on the screen's last row under the window") + First, Bottom, 0);
			Summary.Add(FString::Printf(TEXT("%d | bottom %s | pinned %d,%d-%d,%d | world pixels: edge column %d, last row %d"), Step, bRight ? TEXT("right") : TEXT("left"),
				R.Min.X, R.Min.Y, R.Max.X, R.Max.Y, Side, Bottom));
			AddInfo(Summary.Last());
			const int32 Crop0 = Css(240.f, Step);
			SavePng(Out / FString::Printf(TEXT("%d/Menu_Pinned_Bottom%s.png"), Step, bRight ? TEXT("Right") : TEXT("Left")),
				Crop(P, bRight ? FIntRect(Screen.X - 2 * Crop0, Screen.Y - Crop0, Screen.X, Screen.Y) : FIntRect(0, Screen.Y - Crop0, 2 * Crop0, Screen.Y)));
		}
		PersonalUIMenu::Close(Id, TEXT("test"));
		PersonalUIWindows::Forget(Id);
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}
// 2026-11-27 (gvbz): a pinned main menu window draws its background exactly where the unpinned window draws it; pinning only cuts it
// off at the pinned box and puts the line around it. At every step, at two places and two heights (the Backpack's normal height and
// three slot rows taller): the window unpinned, then pinned in the same place, compared pixel for pixel over the page (the part of
// the pinned box the unpinned window does not cover with its frame).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowPinnedBackgroundTest, "ACE.Personal.UI.MenuWindow.PinnedBackground",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowPinnedBackgroundTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FMenuFixture Fixture(TEXT("PinnedBackground.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIBackpack::SetEmptyPagesForTests(true);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetEmptyPagesForTests(false); };
	const FString Out = PictureDir() / TEXT("MenuPinnedBackground");
	TArray<FString> Summary;
	Summary.Add(TEXT("step | place | height | compared pixels (the page less 40 css px at the frame) | pixels that differ (any channel > 1) | largest channel difference | the frame's edge: pixels, pinned darker"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FIntPoint Screen = FreshDesk(Step, FVector2D(1600.0, 1200.0));
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		const int32 Backpack = Section(TEXT("Backpack"));
		const FString Id = PersonalUIMenu::OpenNew(Backpack, INDEX_NONE, FString(), TEXT("test"));
		D.Options.bQuickShow = false;
		Render(Root, Screen);
		const FIntPoint Places[] = {FIntPoint(Css(40.f, Step), Css(30.f, Step)), FIntPoint(Css(333.f, Step), Css(71.f, Step))};
		for (int32 Tall = 0; Tall < 2; ++Tall)
		{
			if (Tall == 1)
			{
				// Three slot rows taller: the bottom edge, dragged with Quick-show held, as a player does.
				D.MoveTo(Id, Places[0]);
				const int32 Row = PersonalUIBackpack::RowStepPx(Step);
				D.Options.bQuickShow = true;
				D.BeginDrag(Id, EPersonalUIZone::Bottom);
				D.DragTo(FIntPoint(0, 3 * Row), false);
				D.EndDrag();
				D.Options.bQuickShow = false;
			}
			for (int32 Place = 0; Place < 2; ++Place)
			{
				const FString Where = FString::Printf(TEXT("%d%%, place %d, %s"), Step, Place + 1, Tall ? TEXT("taller") : TEXT("normal height"));
				D.MoveTo(Id, Places[Place]);
				PersonalUIMenu::SetPinned(Id, false);
				Render(Root, Screen);
				const FPicture Unpinned = Render(Root, Screen);
				const FIntRect Whole = D.Rect(Id);
				PersonalUIMenu::SetPinned(Id, true);
				Render(Root, Screen);
				const FPicture Pinned = Render(Root, Screen);
				TestEqual(Where + TEXT(": the window stays in place when pinned"), D.Rect(Id), Whole);
				const FIntRect Box = D.PinnedRect(Id);
				// The page: inside the pinned line at the top, inside the unpinned frame at the sides and the bottom.
				const int32 F = D.FramePx(Id), O = D.PinnedLinePx();
				const FIntRect Page(Whole.Min.X + F, Box.Min.Y + O, Whole.Max.X - F, Whole.Max.Y - F);
				TestTrue(Where + TEXT(": the page is inside the pinned box"), Box.Contains(Page.Min) && Page.Max.X <= Box.Max.X && Page.Max.Y <= Box.Max.Y);
				// The unpinned frame draws its inner shading and bevel over the page's left, right and bottom edges (up to about 30 css px
				// in, ragged with the stone), and at 160% the section row's line ends on the page's first row: chrome, not background.
				// Over the rest of the page the two are equal; the edges are reported.
				const int32 Shade = Css(40.f, Step);
				// Run 2 (2026-11-29): the body's fade starts at 90% under the tab rows and at 100% where there are none (pinned), down to
				// 78% at 58 css px; below that the two are equal. That top band is left out (pinned is as dark or darker there).
				const int32 FadeTop = Css(58.f, Step) + 1;
				const FIntRect Inner(Page.Min.X + Shade, Page.Min.Y + FadeTop, Page.Max.X - Shade, Page.Max.Y - Shade);
				int64 Compared = 0, Differ = 0, EdgeCompared = 0, EdgeDarker = 0;
				int32 Largest = 0;
				auto Luma = [](const FColor& C) { return 0.299f * C.R + 0.587f * C.G + 0.114f * C.B; };
				for (int32 Y = Page.Min.Y; Y < Page.Max.Y; ++Y)
				{
					for (int32 X = Page.Min.X; X < Page.Max.X; ++X)
					{
						const FColor A = Unpinned.At(X, Y), B = Pinned.At(X, Y);
						if (Inner.Contains(FIntPoint(X, Y)))
						{
							const int32 Diff = FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B));
							Largest = FMath::Max(Largest, Diff);
							Differ += Diff > 1 ? 1 : 0;
							++Compared;
						}
						else
						{
							EdgeDarker += Luma(B) < Luma(A) - 2.f ? 1 : 0;
							++EdgeCompared;
						}
					}
				}
				TestTrue(Where + FString::Printf(TEXT(": pinned equals unpinned over the page (%lld of %lld pixels differ, largest %d)"), Differ, Compared, Largest), Compared > 0 && Differ == 0);
				Summary.Add(FString::Printf(TEXT("%d | %d | %s | %lld | %lld | %d | edge %lld, pinned darker %lld"), Step, Place + 1, Tall ? TEXT("taller") : TEXT("normal"), Compared, Differ, Largest, EdgeCompared, EdgeDarker));
				AddInfo(Summary.Last());
				if (Place == 0)
				{
					SavePng(Out / FString::Printf(TEXT("%d/%s_Unpinned.png"), Step, Tall ? TEXT("Taller") : TEXT("Normal")), Crop(Unpinned, Whole));
					SavePng(Out / FString::Printf(TEXT("%d/%s_Pinned.png"), Step, Tall ? TEXT("Taller") : TEXT("Normal")), Crop(Pinned, Whole));
				}
			}
		}
		PersonalUIMenu::Close(Id, TEXT("test"));
		PersonalUIWindows::Forget(Id);
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}
// 2026-11-28, fixes from the in-game checks (10, 11): the main menu window and the target bar snap by the thin-frame windows' rule (8 css
// px): to a screen edge, to each other, and two main menu windows to each other; Shift does not snap; a pinned window stays flush;
// the saved place is the snapped one.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowSnappingTest, "ACE.Personal.UI.MenuWindow.Snapping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowSnappingTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	FMenuFixture Fixture(TEXT("Snapping.json"));
	PersonalUITargetBar::SetSnapTargetForTests(true);
	ON_SCOPE_EXIT
	{
		PersonalUITargetBar::ResetPlace();
		PersonalUITargetBar::SetSnapTargetForTests(false);
	};
	for (const int32 Step : {100, 140})
	{
		const FString Where = FString::Printf(TEXT("%d%%"), Step);
		const FIntPoint Screen = FreshDesk(Step, FVector2D(2400.0, 1600.0));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.Options.bUiLocked = false;
		const int32 Snap = D.SnapPx();
		TestEqual(Where + TEXT(": the snapping distance, 8 css px"), Snap, Css(8.f, Step));
		PersonalUITargetBar::ResetPlace();
		const FString Id = PersonalUIMenu::OpenNew(Section(TEXT("Community")), INDEX_NONE, FString(), TEXT("test"));
		auto MoveTo = [&D](const FString& Window, FIntPoint At, bool bShift)
		{
			const FIntRect R = D.Rect(Window);
			if (D.BeginDrag(Window, EPersonalUIZone::Move))
			{
				D.DragTo(At - R.Min, bShift);
				D.EndDrag();
			}
			return D.Rect(Window);
		};
		// A screen edge: within the distance it snaps, one pixel further it does not; Shift does not snap.
		TestEqual(Where + TEXT(": the menu window snaps to the left edge"), MoveTo(Id, FIntPoint(Snap, Css(400.f, Step)), false).Min.X, 0);
		const FPersonalUIWindowSaved* Saved = D.FindSaved(Id);
		TestTrue(Where + TEXT(": its saved place is the snapped one"), Saved && Saved->bHasPlace && Saved->Place.X == 0.0);
		TestEqual(Where + TEXT(": one pixel further: no snap"), MoveTo(Id, FIntPoint(Snap + 1, Css(400.f, Step)), false).Min.X, Snap + 1);
		TestEqual(Where + TEXT(": Shift: no snap"), MoveTo(Id, FIntPoint(Snap - 1, Css(400.f, Step)), true).Min.X, Snap - 1);
		TestEqual(Where + TEXT(": the bottom edge"), MoveTo(Id, FIntPoint(Css(300.f, Step), Screen.Y - D.Rect(Id).Height() - Snap), false).Max.Y, Screen.Y);
		// Pinned: flush on the edges it was snapped to.
		MoveTo(Id, FIntPoint(Snap - 1, Screen.Y - D.Rect(Id).Height() - 2), false);
		PersonalUIWindows::SetPinned(Id, true);
		TestTrue(Where + TEXT(": pinned at the bottom left, flush"), D.PinnedRect(Id).Min.X == 0 && D.PinnedRect(Id).Max.Y == Screen.Y);
		PersonalUIWindows::SetPinned(Id, false);
		// The menu window under the target bar: its top meets the bar's bottom.
		const FIntRect Bar = PersonalUITargetBar::RectPx();
		const FIntRect UnderBar = MoveTo(Id, FIntPoint(Bar.Min.X - Css(200.f, Step), Bar.Max.Y + Snap - 1), false);
		TestEqual(Where + TEXT(": the menu window snaps under the target bar"), UnderBar.Min.Y, Bar.Max.Y);
		// The target bar beside the menu window: its left edge meets the window's right edge; the place kept is the snapped one.
		PersonalUITargetBar::DragTo(FIntPoint(UnderBar.Max.X + Snap, UnderBar.Min.Y + Css(60.f, Step)), false);
		TestEqual(Where + TEXT(": the target bar snaps to the menu window's right edge"), PersonalUITargetBar::RectPx().Min.X, UnderBar.Max.X);
		TestTrue(Where + TEXT(": with a guide while it is dragged"), D.Guides().Num() > 0);
		PersonalUITargetBar::EndMove();
		TestEqual(Where + TEXT(": the bar's saved place is the snapped one"), PersonalUITargetBar::RectPx().Min.X, UnderBar.Max.X);
		TestEqual(Where + TEXT(": the guides go when the drag ends"), D.Guides().Num(), 0);
		// The bar to a screen edge, and with Shift not.
		PersonalUITargetBar::DragTo(FIntPoint(Snap, Css(900.f, Step)), false);
		PersonalUITargetBar::EndMove();
		TestEqual(Where + TEXT(": the target bar snaps to the left edge"), PersonalUITargetBar::RectPx().Min.X, 0);
		PersonalUITargetBar::DragTo(FIntPoint(Snap, Css(900.f, Step)), true);
		PersonalUITargetBar::EndMove();
		TestEqual(Where + TEXT(": the target bar with Shift: no snap"), PersonalUITargetBar::RectPx().Min.X, Snap);
		// Two main menu windows: the second's left edge meets the first's right edge, their tops line up.
		const FIntRect First = MoveTo(Id, FIntPoint(Css(100.f, Step), Css(500.f, Step)), false);
		const FString Second = PersonalUIMenu::OpenNew(Section(TEXT("Spells")), INDEX_NONE, FString(), TEXT("test"));
		const FIntRect Beside = MoveTo(Second, FIntPoint(First.Max.X + Snap, First.Min.Y + Snap), false);
		TestTrue(Where + TEXT(": a second menu window snaps beside the first, tops in line"), Beside.Min.X == First.Max.X && Beside.Min.Y == First.Min.Y);
		PersonalUIMenu::CloseAll(TEXT("test"));
	}
	return true;
}

// 2026-11-29 (gvbz, Tab_line_breaks.png): the gold line runs unbroken from the row into the selected tab's sides. The row's line was
// cut at the selected tab's outer edges, but the tab picture's foot corners are open at the line's rows (they expect the line under
// the side band), so both foot corners showed the ground. This walks every pixel of the line's rows from three line heights outside
// the selected tab to its side band's inner edge, at both foot corners, and up the side band for one line height above the line, in
// both tab rows, at every step, in two sections, not pinned and pinned with Quick-show held (the rows shown); a pixel that is not gold
// (the ground) is a gap. 8x crops of the corners in MenuTabLine.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowTabLineTest, "ACE.Personal.UI.MenuWindow.TabLine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowTabLineTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FMenuFixture Fixture(TEXT("TabLine.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIBackpack::SetEmptyPagesForTests(true);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetEmptyPagesForTests(false); };
	const FString Out = PictureDir() / TEXT("MenuTabLine");
	TArray<FString> Summary;
	Summary.Add(TEXT("step | section, page | pinned | row | the selected tab (x, width) | pixels walked | gaps"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	// Gold: the line's and the frame's colors, light or shaded (the frame's inner shadow darkens them near the window's edge); the ground
	// (stone over the Background Color, the fade) is near grey.
	auto Gold = [](FColor C) { return C.R >= 40 && int32(C.R) - int32(C.B) >= 25; };
	auto Upscale = [](const FPicture& P, int32 K)
	{
		FPicture Big;
		Big.W = P.W * K;
		Big.H = P.H * K;
		Big.Pixels.SetNumUninitialized(Big.W * Big.H);
		for (int32 Y = 0; Y < Big.H; ++Y)
		{
			for (int32 X = 0; X < Big.W; ++X)
			{
				Big.Pixels[Y * Big.W + X] = P.At(X / K, Y / K);
			}
		}
		return Big;
	};
	struct FCase
	{
		const TCHAR* Section;
		const TCHAR* Page;
	};
	const FCase Cases[] = {{TEXT("Character"), TEXT("Information")}, {TEXT("Spells"), TEXT("Spellbook")}};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FIntPoint Screen = FreshDesk(Step, FVector2D(1600.0, 1200.0));
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		const int32 Line = PersonalUISizes::Px(PersonalUISizes::ESize::TabLine, Step);
		for (const FCase& Case : Cases)
		{
			const int32 S = Section(Case.Section);
			const int32 PageIndex = PersonalUIMenu::FindPage(S, Case.Page);
			const FString Id = PersonalUIMenu::OpenNew(S, PageIndex, FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(Css(40.f, Step), Css(30.f, Step)));
			for (const bool bPinned : {false, true})
			{
				PersonalUIMenu::SetPinned(Id, bPinned);
				D.Options.bQuickShow = bPinned;
				Render(Root, Screen);
				const FPicture P = Render(Root, Screen);
				const TSharedPtr<SPersonalUIMenuWindow> Window = PersonalUIMenu::FindWidget(Id);
				if (!TestTrue(FString::Printf(TEXT("%d%%: the %s window"), Step, Case.Section), Window.IsValid()))
				{
					continue;
				}
				for (int32 RowIndex = 0; RowIndex < 2; ++RowIndex)
				{
					const TSharedPtr<SPersonalUITabs> Tabs = RowIndex == 0 ? Window->GetSectionTabs() : Window->GetPageTabs();
					const FString Where = FString::Printf(TEXT("%d%%, %s %s, %s, %s row"), Step, Case.Section, Case.Page, bPinned ? TEXT("pinned (Quick-show)") : TEXT("not pinned"),
						RowIndex == 0 ? TEXT("section") : TEXT("page"));
					if (!TestTrue(Where + TEXT(": a selected tab"), Tabs && Tabs->GetTabs().IsValidIndex(Tabs->GetSelected())))
					{
						continue;
					}
					const FIntRect Row = RectOf(Tabs);
					const FIntRect Sel = RectOf(Tabs->GetTabs()[Tabs->GetSelected()]);
					int32 Walked = 0, Gaps = 0;
					FString First;
					auto Walk = [&](int32 X, int32 Y)
					{
						if (X < Row.Min.X || X >= Row.Max.X)
						{
							return;
						}
						++Walked;
						const FColor C = P.At(X, Y);
						if (!Gold(C))
						{
							if (Gaps++ == 0)
							{
								First = FString::Printf(TEXT("first at %d,%d from the tab's %s foot corner: %d,%d,%d"), X < Sel.Min.X + Sel.Width() / 2 ? X - Sel.Min.X : Sel.Max.X - 1 - X,
									Row.Max.Y - 1 - Y, X < Sel.Min.X + Sel.Width() / 2 ? TEXT("left") : TEXT("right"), C.R, C.G, C.B);
							}
						}
					};
					for (int32 Y = Row.Max.Y - Line; Y < Row.Max.Y; ++Y)
					{
						for (int32 K = -3 * Line; K < Line; ++K)
						{
							Walk(Sel.Min.X + K, Y);
							Walk(Sel.Max.X - 1 - K, Y);
						}
					}
					// Up the side band for one line height above the line. Beside the window's frame (the first tab) its inner 2 css px are
					// the frame's dark edge, as in the references (Menu_Spells at 160%): left out there.
					const FIntRect Win = D.Rect(Id);
					const int32 InL = Win.Min.X + D.FramePx(Id) + Css(2.f, Step), InR = Win.Max.X - D.FramePx(Id) - Css(2.f, Step);
					for (int32 Y = Row.Max.Y - 2 * Line; Y < Row.Max.Y - Line; ++Y)
					{
						for (int32 K = 1; K < Line; ++K)
						{
							if (Sel.Min.X + K >= InL)
							{
								Walk(Sel.Min.X + K, Y);
							}
							if (Sel.Max.X - 1 - K < InR)
							{
								Walk(Sel.Max.X - 1 - K, Y);
							}
						}
					}
					Summary.Add(FString::Printf(TEXT("%d | %s, %s | %s | %s | %d, %d | %d | %d%s%s"), Step, Case.Section, Case.Page, bPinned ? TEXT("yes") : TEXT("no"),
						RowIndex == 0 ? TEXT("section") : TEXT("page"), Sel.Min.X - Row.Min.X, Sel.Width(), Walked, Gaps, Gaps ? TEXT(": ") : TEXT(""), *First));
					TestTrue(Where + FString::Printf(TEXT(": the line unbroken into the selected tab's sides (%d pixels walked, %d gaps%s%s)"), Walked, Gaps,
						Gaps ? TEXT("; ") : TEXT(""), *First), Walked > 0 && Gaps == 0);
					if (Step == 100 || Step == 140)
					{
						const int32 C = 6 * Line;
						for (const bool bLeft : {true, false})
						{
							const int32 X = bLeft ? Sel.Min.X - C / 2 : Sel.Max.X - C / 2;
							SavePng(Out / FString::Printf(TEXT("%d/%s_%s_%s_%s_%s_x8.png"), Step, Case.Section, Case.Page, bPinned ? TEXT("Pinned") : TEXT("Default"),
								RowIndex == 0 ? TEXT("SectionRow") : TEXT("PageRow"), bLeft ? TEXT("Left") : TEXT("Right")),
								Upscale(Crop(P, FIntRect(X, Row.Max.Y - C, X + C, Row.Max.Y + C / 3)), 8));
						}
					}
				}
			}
			PersonalUIMenu::SetPinned(Id, false);
			D.Options.bQuickShow = false;
			PersonalUIMenu::CloseAll(TEXT("test"));
		}
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}

// Long check fixes (plan 46, 2026-12-10): several windows, the keys' window and the gems' windows. The keys act on the window they
// opened (B then L turn it from the Backpack to Fellowship); a gem opens its own window on the page its section last showed and leaves
// the others as they are; lit while any window shows its section; a press on a lit gem closes the window that shows it (its own first);
// the keys never change a gem's window; a key whose page another window shows brings that one to the front and changes nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuWindowKeysAndGemsTest, "ACE.Personal.UI.MenuWindow.KeysAndGems",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuWindowKeysAndGemsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMenuWindowTests;
	FMenuFixture Fixture(TEXT("KeysAndGems.json"));
	FreshDesk(100);
	auto Key = [](const TCHAR* Label) { FPersonalNewInterface::OpenSection(Label); };
	auto Lit = [](const TCHAR* Name) { return !PersonalUIMenu::GemWindow(Section(Name)).IsEmpty(); };

	Key(TEXT("Backpack"));
	const FString K = PersonalUIMenu::FrontWindow();
	TestTrue(TEXT("B: the keys' window on the Backpack"), PersonalUIMenu::KeysWindow() == K && Shows(K, TEXT("Backpack"), nullptr));
	Key(TEXT("Community"));
	TestTrue(TEXT("then L: the same window turns to Fellowship"), PersonalUIMenu::OpenWindows().Num() == 1 && Shows(K, TEXT("Community"), TEXT("Fellowship")));

	// A gem on another section: its own new window, on the page the section last showed; the keys' window stays.
	PersonalUIMenu::SetLastShownPageForTests(Section(TEXT("Character")), Page(TEXT("Character"), TEXT("Attributes")));
	const FString G = PersonalUIMenu::GemPress(Section(TEXT("Character")), TEXT("test"));
	TestTrue(TEXT("Character gem: a new window on its last page, Attributes"), !G.IsEmpty() && G != K && Shows(G, TEXT("Character"), TEXT("Attributes")));
	TestTrue(TEXT("it is a gem's window, lit; the keys' window is as it was"), PersonalUIMenu::IsGemWindow(G) && Lit(TEXT("Character")) && Shows(K, TEXT("Community"), TEXT("Fellowship")));
	TestEqual(TEXT("two windows"), PersonalUIMenu::OpenWindows().Num(), 2);

	// The keys act on their window, also with the gem's window in front; never on the gem's.
	Key(TEXT("Spells"));
	TestTrue(TEXT("a key turns the keys' window, the gem's stays"), Shows(K, TEXT("Spells"), TEXT("Spellbook")) && Shows(G, TEXT("Character"), TEXT("Attributes")));
	TestEqual(TEXT("and brings it to the front"), PersonalUIMenu::FrontWindow(), K);
	// A key whose page the gem's window shows: that window comes to the front, nothing else changes.
	PersonalUIMenu::OnPageTab(G, Page(TEXT("Character"), TEXT("Skills")));
	Key(TEXT("Character"));
	TestTrue(TEXT("Character's key with Skills in the gem's window: it comes to the front, nothing changes"), PersonalUIMenu::FrontWindow() == G
		&& Shows(G, TEXT("Character"), TEXT("Skills")) && Shows(K, TEXT("Spells"), TEXT("Spellbook")) && PersonalUIMenu::OpenWindows().Num() == 2);

	// A gem on the section the keys' window shows: lit; its press closes that window.
	TestTrue(TEXT("Spells gem lit while the keys' window shows Spells"), Lit(TEXT("Spells")));
	PersonalUIMenu::GemPress(Section(TEXT("Spells")), TEXT("test"));
	TestTrue(TEXT("a press on the lit gem closes the window that shows it"), !PersonalUIMenu::IsOpen(K) && PersonalUIMenu::IsOpen(G) && !Lit(TEXT("Spells")));
	// The keys never take a gem's window: with only the gem's open, a key opens its own.
	Key(TEXT("Community"));
	const FString K2 = PersonalUIMenu::KeysWindow();
	TestTrue(TEXT("a key with only a gem's window open opens a new window"), !K2.IsEmpty() && K2 != G && Shows(K2, TEXT("Community"), TEXT("Fellowship"))
		&& Shows(G, TEXT("Character"), TEXT("Skills")));

	// Two windows show the section: a press on the lit gem closes the gem's own first.
	Key(TEXT("Character"));
	TestTrue(TEXT("Character's key: Skills is in the gem's window, it comes to the front"), PersonalUIMenu::FrontWindow() == G);
	PersonalUIMenu::Show(K2, Section(TEXT("Character")), Page(TEXT("Character"), TEXT("Attributes")), TEXT("test"));
	TestTrue(TEXT("both show Character"), Shows(K2, TEXT("Character"), TEXT("Attributes")) && Shows(G, TEXT("Character"), TEXT("Skills")));
	PersonalUIWindows::Raise(K2);
	PersonalUIMenu::GemPress(Section(TEXT("Character")), TEXT("test"));
	TestTrue(TEXT("the gem's own window closes first, the keys' window stays"), !PersonalUIMenu::IsOpen(G) && PersonalUIMenu::IsOpen(K2) && Lit(TEXT("Character")));
	PersonalUIMenu::GemPress(Section(TEXT("Character")), TEXT("test"));
	TestTrue(TEXT("a second press closes the other window that shows it"), !PersonalUIMenu::IsOpen(K2) && !Lit(TEXT("Character")));

	// An id used again: a new keys' window never reads as a gem's.
	const FString G2 = PersonalUIMenu::GemPress(Section(TEXT("World")), TEXT("test"));
	PersonalUIMenu::Close(G2, TEXT("test"));
	Key(TEXT("Backpack"));
	const FString K3 = PersonalUIMenu::KeysWindow();
	TestTrue(TEXT("the id a closed gem window had is the keys' window now, not a gem's"), K3 == G2 && !PersonalUIMenu::IsGemWindow(K3));
	PersonalUIMenu::CloseAll(TEXT("test"));
	return true;
}

#endif

