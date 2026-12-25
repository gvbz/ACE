#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestTextures.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "Algo/Find.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Components/VerticalBox.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDevice.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Slate/WidgetRenderer.h"
#include "Brushes/SlateColorBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "ACERuntimeOptions.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIResourceResolver.h"
#include "UI/ACEVideoSettingsWidget.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Tests/Personal/PersonalUIGroundCheck.h"

namespace PersonalUIThemeTests
{
	using PersonalUISizes::ESize;

	/** The options are read from a file of the test's own, never the developer's. */
	struct FSettingsFixture
	{
		FString Previous;
		FConfigFile File;
		explicit FSettingsFixture(const TCHAR* Name)
		{
			Previous = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / Name;
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
		}
		~FSettingsFixture()
		{
			GGameUserSettingsIni = Previous;
		}
	};

	/** The test step and console override are put back, and the style forgets a test folder. */
	struct FScaleFixture
	{
		IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.InterfaceScale"));
		int32 Saved = Variable ? Variable->GetInt() : 0;
		~FScaleFixture()
		{
			if (Variable)
			{
				Variable->Set(Saved, ECVF_SetByConsole);
			}
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
		}
	};

	/**
	 * The theme's bake folder (README.md, Reference/<step>/*.png, Reference/rects.json), from -PersonalUITheme="<folder>".
	 * Without it the tests check against the rounding rule only and draw without comparing.
	 */
	FString ThemeDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUITheme="), Dir) ? Dir : FString();
	}

	/** Where the pictures go: -PersonalUIPictures="<folder>", else Saved/Automation/PersonalUI. */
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
		FColor At(int32 X, int32 Y) const { return Pixels[Y * W + X]; }
	};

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

	/** Draws a widget offscreen, under an outer scale like Desktop UI Scale's. */
	FPicture Render(const TSharedRef<SWidget>& Content, FIntPoint Size, float OuterScale)
	{
		FPicture Out;
		FWidgetRenderer Renderer(true, true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(FVector2D(Size), TF_Bilinear, false); // Gamma in the shader into a plain target, as Slate draws to the screen.
		const TSharedRef<SWidget> Root = SNew(SDPIScaler).DPIScale(OuterScale)[Content];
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

	/** On the reference's ground (#303034), the content centered on whole pixels at the step. */
	TSharedRef<SWidget> OnGround(const TSharedRef<SWidget>& Content)
	{
		static const FSlateColorBrush Ground(FLinearColor(FColor(0x30, 0x30, 0x34)));
		return SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[SNew(SPersonalUISnapCenter)[Content]]];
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

	struct FRefRect
	{
		double X = 0, Y = 0, W = 0, H = 0;
	};

	TArray<FRefRect> RefRects(const TSharedPtr<FJsonObject>& Window, const TCHAR* Key)
	{
		TArray<FRefRect> Out;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Window || !Window->TryGetArrayField(Key, Values) || Values->Num() == 0)
		{
			return Out;
		}
		auto One = [](const TArray<TSharedPtr<FJsonValue>>& A)
		{
			FRefRect R;
			if (A.Num() == 4)
			{
				R = {A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber(), A[3]->AsNumber()};
			}
			return R;
		};
		if ((*Values)[0]->Type == EJson::Array)
		{
			for (const TSharedPtr<FJsonValue>& V : *Values)
			{
				Out.Add(One(V->AsArray()));
			}
		}
		else
		{
			Out.Add(One(*Values));
		}
		return Out;
	}

	/** Lit pixels: where two pictures (or textures) differ by more than 32 in any channel, inside an area. */
	struct FInk
	{
		int32 MinX = MAX_int32, MaxX = MIN_int32, MinY = MAX_int32, MaxY = MIN_int32, Count = 0;
		/** Centers of the lit columns and rows, a pixel spanning [i, i + 1). */
		double CenterX() const { return (MinX + MaxX + 1) / 2.0; }
		double CenterY() const { return (MinY + MaxY + 1) / 2.0; }
	};

	FInk InkBetween(const FPicture& A, const FPicture& B, const FIntRect& Area, bool bAlpha = false)
	{
		FInk Ink;
		if (A.W != B.W || A.H != B.H)
		{
			return Ink;
		}
		for (int32 Y = FMath::Max(0, Area.Min.Y); Y < FMath::Min(A.H, Area.Max.Y); ++Y)
		{
			for (int32 X = FMath::Max(0, Area.Min.X); X < FMath::Min(A.W, Area.Max.X); ++X)
			{
				const FColor P = A.At(X, Y), Q = B.At(X, Y);
				int32 D = FMath::Max3(FMath::Abs(P.R - Q.R), FMath::Abs(P.G - Q.G), FMath::Abs(P.B - Q.B));
				D = bAlpha ? FMath::Max(D, FMath::Abs(P.A - Q.A)) : D;
				if (D > 32)
				{
					Ink.MinX = FMath::Min(Ink.MinX, X);
					Ink.MaxX = FMath::Max(Ink.MaxX, X);
					Ink.MinY = FMath::Min(Ink.MinY, Y);
					Ink.MaxY = FMath::Max(Ink.MaxY, Y);
					++Ink.Count;
				}
			}
		}
		return Ink;
	}

	/** A label's width in pixels at a step. */
	int32 TextWidthPx(const FString& Text, int32 Step)
	{
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		return FMath::CeilToInt(float(Measure->Measure(Text, FPersonalUIStyle::Get().Font(PersonalUISizes::EText::Button), Step / 100.f).X));
	}

	/** Captures the PersonalUI log lines. */
	struct FCapture : FOutputDevice
	{
		TArray<FString> Lines;
		FCapture() { GLog->AddOutputDevice(this); }
		virtual ~FCapture() override { GLog->RemoveOutputDevice(this); }
		virtual void Serialize(const TCHAR* V, ELogVerbosity::Type, const FName&) override
		{
			if (FCString::Strstr(V, TEXT("PersonalUI:")))
			{
				Lines.Add(V);
			}
		}
		int32 Count(const FString& Text) const
		{
			GLog->Flush();
			return Lines.FilterByPredicate([&Text](const FString& L) { return L.Contains(Text); }).Num();
		}
	};

	/** The window shadow: how far it reaches outside the window and how dark it is, in the texture and drawn. */
	namespace ShadowCheck
	{
		struct FResult
		{
			/** Farthest pixel that is not empty (texture) or differs from the ground (drawn), straight out from each side: left, top, right, bottom. */
			int32 Reach[4] = {0, 0, 0, 0};
			/** Pixels farther than the limit from the window (Euclidean, corners included) that are not empty or differ from the ground. */
			int32 BeyondLimit = 0;
			/** Texture: the largest alpha of those pixels. */
			int32 BeyondLimitMaxAlpha = 0;
			int32 MaxAlpha = 0;
			int32 EdgeNonZero = 0;
			int32 EdgeMaxAlpha = 0;
			/** Drawn: the largest darkening against the ground where the frame texture is empty (the shadow alone), 0..1. */
			double MaxDarkening = 0;
			int32 Brighter = 0;
		};

		/** Distance of a pixel from a rectangle (Min inclusive, Max exclusive): 0 inside, else per axis and Euclidean. */
		void Distance(const FIntRect& R, int32 X, int32 Y, int32& Dx, int32& Dy)
		{
			Dx = X < R.Min.X ? R.Min.X - X : X >= R.Max.X ? X - R.Max.X + 1 : 0;
			Dy = Y < R.Min.Y ? R.Min.Y - Y : Y >= R.Max.Y ? Y - R.Max.Y + 1 : 0;
		}

		void AddReach(FResult& R, int32 X, int32 Y, const FIntRect& Rect, int32 Dx, int32 Dy)
		{
			if (Dy == 0 && Dx > 0)
			{
				int32& Side = X < Rect.Min.X ? R.Reach[0] : R.Reach[2];
				Side = FMath::Max(Side, Dx);
			}
			else if (Dx == 0 && Dy > 0)
			{
				int32& Side = Y < Rect.Min.Y ? R.Reach[1] : R.Reach[3];
				Side = FMath::Max(Side, Dy);
			}
		}

		/** A nine-slice texture whose window (its transparent middle) sits Pad pixels in from every side. */
		FResult OfTexture(const FPicture& P, int32 Pad, int32 Limit)
		{
			FResult R;
			const FIntRect Hole(Pad, Pad, P.W - Pad, P.H - Pad);
			for (int32 Y = 0; Y < P.H; ++Y)
			{
				for (int32 X = 0; X < P.W; ++X)
				{
					const int32 A = P.At(X, Y).A;
					if (X == 0 || Y == 0 || X == P.W - 1 || Y == P.H - 1)
					{
						R.EdgeNonZero += A > 0 ? 1 : 0;
						R.EdgeMaxAlpha = FMath::Max(R.EdgeMaxAlpha, A);
					}
					R.MaxAlpha = FMath::Max(R.MaxAlpha, A);
					int32 Dx = 0, Dy = 0;
					Distance(Hole, X, Y, Dx, Dy);
					if (A == 0 || (Dx == 0 && Dy == 0))
					{
						continue;
					}
					AddReach(R, X, Y, Hole, Dx, Dy);
					if (FMath::Sqrt(double(Dx * Dx + Dy * Dy)) > Limit)
					{
						++R.BeyondLimit;
						R.BeyondLimitMaxAlpha = FMath::Max(R.BeyondLimitMaxAlpha, A);
					}
				}
			}
			return R;
		}

		/** Where the frame texture, drawn as a nine-slice over the window grown by its pad, has a pixel that is not empty. */
		struct FFrameMask
		{
			const FPicture* Frame = nullptr;
			FIntRect Drawn;
			FMargin Margins;
			static int32 Axis(int32 O, int32 Length, int32 Tex, int32 Low, int32 High)
			{
				if (O < Low) return O;
				if (O >= Length - High) return Tex - (Length - O);
				const int32 Middle = FMath::Max(1, Length - Low - High);
				return Low + FMath::Min(Tex - Low - High - 1, (O - Low) * FMath::Max(1, Tex - Low - High) / Middle);
			}
			bool Covers(int32 X, int32 Y) const
			{
				if (!Frame || !Drawn.Contains(FIntPoint(X, Y)))
				{
					return false;
				}
				const int32 Tx = Axis(X - Drawn.Min.X, Drawn.Width(), Frame->W, FMath::RoundToInt(Margins.Left), FMath::RoundToInt(Margins.Right));
				const int32 Ty = Axis(Y - Drawn.Min.Y, Drawn.Height(), Frame->H, FMath::RoundToInt(Margins.Top), FMath::RoundToInt(Margins.Bottom));
				return Tx >= 0 && Ty >= 0 && Tx < Frame->W && Ty < Frame->H && Frame->At(Tx, Ty).A > 0;
			}
		};

		/** A window drawn on a flat ground: what differs from the ground outside the window's rectangle (frame included). */
		FResult OfPicture(const FPicture& P, const FIntRect& Window, FColor Ground, int32 Limit, const FFrameMask& FrameMask)
		{
			FResult R;
			for (int32 Y = 0; Y < P.H; ++Y)
			{
				for (int32 X = 0; X < P.W; ++X)
				{
					int32 Dx = 0, Dy = 0;
					Distance(Window, X, Y, Dx, Dy);
					const FColor C = P.At(X, Y);
					if ((Dx == 0 && Dy == 0) || (C.R == Ground.R && C.G == Ground.G && C.B == Ground.B))
					{
						continue;
					}
					AddReach(R, X, Y, Window, Dx, Dy);
					const double D = FMath::Sqrt(double(Dx * Dx + Dy * Dy));
					R.BeyondLimit += D > Limit ? 1 : 0;
					if (!FrameMask.Covers(X, Y))
					{
						const double Dark = FMath::Max3(1.0 - double(C.R) / Ground.R, 1.0 - double(C.G) / Ground.G, 1.0 - double(C.B) / Ground.B);
						R.MaxDarkening = FMath::Max(R.MaxDarkening, Dark);
						R.Brighter += (C.R > Ground.R || C.G > Ground.G || C.B > Ground.B) ? 1 : 0;
					}
				}
			}
			return R;
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------------

// The first-start rule, the option, the console override and the options row.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIThemeScaleTest, "ACE.Personal.UI.Theme.Scale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIThemeScaleTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIThemeTests;
	FSettingsFixture Settings(TEXT("PersonalUIScale.ini"));
	FScaleFixture Scale;
	PersonalUIScale::ResetForTests();
	if (!TestNotNull(TEXT("personal.InterfaceScale exists"), Scale.Variable))
	{
		return false;
	}
	Scale.Variable->Set(0, ECVF_SetByConsole);

	// The first-start rule at the border heights.
	// Three bands, 140 and 160 folded into 120.
	const TPair<int32, int32> Borders[] = {{600, 80}, {900, 80}, {901, 100}, {1080, 100}, {1200, 100}, {1201, 120}, {1440, 120}, {1600, 120},
		{1601, 120}, {2000, 120}, {2001, 120}, {2160, 120}};
	for (const TPair<int32, int32>& Border : Borders)
	{
		TestEqual(FString::Printf(TEXT("Screen height %d"), Border.Key), PersonalUIScale::StepForScreenHeight(Border.Key), Border.Value);
	}

	// The option: label, default, range.
	const auto* Option = Algo::FindByPredicate(ACERuntimeOptions::Values, [](const ACERuntimeOptions::FOption& O) { return FCString::Strcmp(O.Key, PersonalUIScale::OptionKey) == 0; });
	if (TestNotNull(TEXT("Option PersonalInterfaceScale"), Option))
	{
		TestEqual(TEXT("Option label"), FString(Option->Label), FString(TEXT("Interface Scale")));
		TestEqual(TEXT("Option minimum"), Option->Min, 80.f);
		TestEqual(TEXT("Option maximum"), Option->Max, 160.f);
		TestEqual(TEXT("Option default"), Option->Default, 100.f);
	}

	// First start: nothing saved, the height not known yet, then known.
	FCapture Log;
	int32 Changes = 0;
	const FDelegateHandle Handle = PersonalUIScale::OnChanged().AddLambda([&Changes] { ++Changes; });
	ON_SCOPE_EXIT { PersonalUIScale::OnChanged().Remove(Handle); };
	TestFalse(TEXT("No saved value at first"), PersonalUIScale::HasSavedValue());
	PersonalUIScale::Update(0);
	TestFalse(TEXT("Nothing saved while the height is not known"), PersonalUIScale::HasSavedValue());
	TestEqual(TEXT("No line while the height is not known"), Log.Count(TEXT("PersonalUI:")), 0);
	PersonalUIScale::Update(1440);
	TestTrue(TEXT("Saved at first start"), PersonalUIScale::HasSavedValue());
	TestEqual(TEXT("3440x1440 starts at 120%"), PersonalUIScale::Step(), 120);
	TestEqual(TEXT("Saved value"), ACERuntimeOptions::Get(PersonalUIScale::OptionKey), 120.f);
	TestEqual(TEXT("First-start line"), Log.Count(TEXT("PersonalUI: Interface Scale 120% (first start, screen height 1440)")), 1);
	PersonalUIScale::Update(2160);
	TestEqual(TEXT("A saved value is not replaced by the height"), PersonalUIScale::Step(), 120);
	TestEqual(TEXT("No line without a change"), Log.Count(TEXT("PersonalUI:")), 1);
	TestEqual(TEXT("Defaults' step for the screen seen last (2160 tall): 120"), PersonalUIScale::DefaultStep(), 120);
	Log.Lines.Reset();
	PersonalUIScale::Update(1440);
	Log.Lines.Reset();

	// The console override, not saved; 0 follows the option again.
	Scale.Variable->Set(110, ECVF_SetByConsole);
	PersonalUIScale::Update(0);
	TestEqual(TEXT("Console 110"), PersonalUIScale::Step(), 110);
	TestEqual(TEXT("Console is not saved"), PersonalUIScale::SavedStep(), 120);
	TestEqual(TEXT("Console line"), Log.Count(TEXT("PersonalUI: Interface Scale 110% (console)")), 1);
	Scale.Variable->Set(0, ECVF_SetByConsole);
	PersonalUIScale::Update(0);
	TestEqual(TEXT("0 follows the option"), PersonalUIScale::Step(), 120);
	TestEqual(TEXT("Back to the option line"), Log.Count(TEXT("PersonalUI: Interface Scale 120% (option)")), 1);
	AddExpectedMessagePlain(TEXT("personal.InterfaceScale 130 is not a step"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	Scale.Variable->Set(130, ECVF_SetByConsole);
	PersonalUIScale::Update(0);
	TestEqual(TEXT("130 is not a step: the option"), PersonalUIScale::Step(), 120);
	Scale.Variable->Set(0, ECVF_SetByConsole);

	// The option changes.
	PersonalUIScale::Save(93);
	PersonalUIScale::Update(0);
	TestEqual(TEXT("Option 93"), PersonalUIScale::Step(), 93);
	TestEqual(TEXT("Option line"), Log.Count(TEXT("PersonalUI: Interface Scale 93% (option)")), 1);
	TestEqual(TEXT("One broadcast per change (120, 110, 120, 93)"), Changes, 4);
	TestEqual(TEXT("One line per change"), Log.Count(TEXT("PersonalUI: Interface Scale ")), 3);

	// The range is 80 to 120 by 1; a saved 140 or 160 (from before) reads as 120, and is saved as 120 at the next change.
	TestTrue(TEXT("80 to 120 are steps"), PersonalUIScale::IsStep(80) && PersonalUIScale::IsStep(87) && PersonalUIScale::IsStep(113) && PersonalUIScale::IsStep(120));
	TestFalse(TEXT("79, 121, 140 and 160 are not"), PersonalUIScale::IsStep(79) || PersonalUIScale::IsStep(121) || PersonalUIScale::IsStep(140) || PersonalUIScale::IsStep(160));
	TestEqual(TEXT("Nearest: 92.6 is 93"), PersonalUIScale::NearestStep(92.6f), 93);
	TestEqual(TEXT("Nearest: 60 is 80, 200 is 120"), PersonalUIScale::NearestStep(60.f) * 1000 + PersonalUIScale::NearestStep(200.f), 80 * 1000 + 120);
	for (const float Old : {140.f, 160.f})
	{
		ACERuntimeOptions::Set(PersonalUIScale::OptionKey, Old);
		PersonalUIScale::Update(0);
		TestEqual(FString::Printf(TEXT("A saved %.0f reads as 120"), Old), PersonalUIScale::SavedStep(), 120);
		TestEqual(FString::Printf(TEXT("A saved %.0f draws at 120"), Old), PersonalUIScale::Step(), 120);
	}
	TestEqual(TEXT("The option itself keeps its range (ACERuntimeOptions.h:55 unchanged): 160 stays until the next change"), ACERuntimeOptions::Get(PersonalUIScale::OptionKey), 160.f);
	PersonalUIScale::Save(PersonalUIScale::SavedStep());
	TestEqual(TEXT("Saved again: 120"), ACERuntimeOptions::Get(PersonalUIScale::OptionKey), 120.f);
	// Defaults: the first-start value for the screen (1440 tall: 120).
	PersonalUIScale::Save(95);
	TestTrue(TEXT("Defaults changes 95"), PersonalUIScale::SetDefault());
	TestEqual(TEXT("Defaults: 120 for a 1440 screen"), PersonalUIScale::SavedStep(), 120);
	TestFalse(TEXT("Defaults again: no change"), PersonalUIScale::SetDefault());
	// The Shortcut Menu's own rule, kept: the nearest baked set, rounded to 20.
	const TPair<float, int32> Sets[] = {{80.f, 80}, {89.f, 80}, {90.f, 100}, {93.f * 1.5f, 140}, {120.f * 2.f, 160}, {100.f * 1.5f, 160}, {109.f, 100}, {110.f, 120}, {60.f, 80}};
	for (const TPair<float, int32>& Set : Sets)
	{
		TestEqual(FString::Printf(TEXT("Shortcut Menu set at %.1f%%"), Set.Key), PersonalUIScale::NearestTextureSet(Set.Key), Set.Value);
	}

	// Units: whole physical pixels at every step.
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		for (const PersonalUISizes::FSizeRow& Row : PersonalUISizes::Table())
		{
			const float Physical = PersonalUIScale::Units(Row.Size) * Step / 100.f;
			TestTrue(FString::Printf(TEXT("%s at %d%% lands on whole pixels"), Row.Name, Step), FMath::Abs(Physical - FMath::RoundToFloat(Physical)) < 1e-3f);
		}
		TestTrue(FString::Printf(TEXT("Scaler under Desktop UI Scale 150%% at %d%%"), Step),
			FMath::IsNearlyEqual(SPersonalUIScaler::FactorFor(1.5f) * 1.5f, Step / 100.f, 1e-5f));
	}
	PersonalUIScale::SetTestStep(0);

	// The options row: a combo with the five steps under New Interface, the last row of the window; a choice saves at once.
	auto* Resources = NewObject<UACEUIResourceResolver>();
	Resources->Initialize(nullptr);
	auto* Canvas = NewObject<UACEUICanvasWidget>();
	Canvas->Initialize();
	Canvas->SetResourceResolver(Resources);
	auto* Options = NewObject<UACEVideoSettingsWidget>(Canvas);
	Options->Initialize();
	const TSharedRef<SWidget> OptionsSlate = Options->TakeWidget();
	// Stage E5 (item 5): Interface Scale moved to Settings, Game Play; the retail Config page no longer has the row.
	TestNull(TEXT("No Interface Scale row on the retail Config page"), Options->WidgetTree->FindWidget(PersonalUIScale::OptionKey));
	// The Shortcut Bars (2026-11-29): the New Interface row left too (the plugin entry New Interface is its switch).
	TestNull(TEXT("No New Interface row on the retail Config page"), Options->WidgetTree->FindWidget(TEXT("PersonalNewInterface")));
	return true;
}

// The size table against the theme's README, and the text sizes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIThemeSizesTest, "ACE.Personal.UI.Theme.Sizes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIThemeSizesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIThemeTests;
	// 29 from stage B1, 19 from the B2 table (its Item slot and Scrollbar width rows are B1's).
	TestEqual(TEXT("48 sizes"), PersonalUISizes::Table().Num(), 48);
	for (const PersonalUISizes::FSizeRow& Row : PersonalUISizes::Table())
	{
		// Every step from 80 to 120 by 1. Half to even, as the bake: the 4.5 css gem band is 4 px at 100%.
		for (int32 Step = PersonalUISizes::MinStep; Step <= PersonalUISizes::MaxStep; ++Step)
		{
			const int32 Expected = int32(FMath::RoundHalfToEven(double(Row.Css) * Step / 100.0));
			TestEqual(FString::Printf(TEXT("%s at %d%% is round(css * step / 100)"), Row.Name, Step), PersonalUISizes::Px(Row.Size, Step), Expected);
			TestEqual(FString::Printf(TEXT("%s at %d%%: CssPx the same"), Row.Name, Step), PersonalUISizes::CssPx(Row.Css, Step), Expected);
		}
	}

	// The README's tables, row by row, when the theme files are on this computer.
	FString Readme;
	if (FFileHelper::LoadFileToString(Readme, *(ThemeDir() / TEXT("README.md"))))
	{
		TSet<FString> Found;
		TArray<FString> Lines;
		Readme.ParseIntoArrayLines(Lines);
		for (const FString& Line : Lines)
		{
			TArray<FString> Cells;
			Line.ParseIntoArray(Cells, TEXT("|"), true);
			for (FString& Cell : Cells)
			{
				Cell.TrimStartAndEndInline();
			}
			if (Cells.Num() != 7 || !Cells[1].IsNumeric())
			{
				continue;
			}
			const PersonalUISizes::FSizeRow* Row = Algo::FindByPredicate(PersonalUISizes::Table(), [&Cells](const PersonalUISizes::FSizeRow& R) { return Cells[0] == R.Name; });
			if (!TestNotNull(FString::Printf(TEXT("README row '%s' is in the client's table"), *Cells[0]), Row))
			{
				continue;
			}
			Found.Add(Cells[0]);
			TestEqual(FString::Printf(TEXT("%s css"), Row->Name), Row->Css, FCString::Atof(*Cells[1]));
			for (int32 I = 0; I < PersonalUITestSteps::NumSteps; ++I)
			{
				const int32 Step = PersonalUITestSteps::AllSteps[I];
				TestEqual(FString::Printf(TEXT("%s at %d%% as the README"), Row->Name, Step), PersonalUISizes::Px(Row->Size, Step), FCString::Atoi(*Cells[2 + I]));
			}
		}
		TestEqual(TEXT("Every README size row found"), Found.Num(), PersonalUISizes::Table().Num());
	}
	else
	{
		AddInfo(TEXT("The theme's README is not on this computer; checked against the rounding rule only."));
	}

	// Text: Slate size css * 0.75 (the scaler applies the step), the README's per-step sizes, line heights.
	struct FExpected { int32 Css; float Value[5]; };
	// 15 css px since 2026-11-29 (the README's "Text at 15 px"; the "Text" table's per-step sizes: 9, 11.25, 13.5, 15.75, 18).
	// At the five test steps 80, 90, 100, 110, 120.
	const FExpected Sizes[] = {{13, {7.8f, 8.775f, 9.75f, 10.725f, 11.7f}}, {15, {9.f, 10.125f, 11.25f, 12.375f, 13.5f}}, {17, {10.2f, 11.475f, 12.75f, 14.025f, 15.3f}}};
	for (const PersonalUISizes::FTextRow& Text : PersonalUISizes::Texts())
	{
		const auto* Expected = Algo::FindByPredicate(Sizes, [&Text](const FExpected& S) { return S.Css == Text.Css; });
		if (!TestNotNull(FString::Printf(TEXT("%s size in the README"), Text.Name), Expected))
		{
			continue;
		}
		for (int32 I = 0; I < PersonalUITestSteps::NumSteps; ++I)
		{
			TestTrue(FString::Printf(TEXT("%s Slate size at %d%%"), Text.Name, PersonalUITestSteps::AllSteps[I]),
				FMath::IsNearlyEqual(PersonalUISizes::FontSize(Text.Text) * PersonalUITestSteps::AllSteps[I] / 100.f, Expected->Value[I], 1e-3f));
		}
	}
	TestEqual(TEXT("Body line height at 120%"), PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Body, 120), 25);
	TestEqual(TEXT("Title line height at 110%"), PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Title, 110), 24);
	TestEqual(TEXT("Title letter spacing 0.04em"), PersonalUISizes::Text(PersonalUISizes::EText::Title).LetterSpacing, 40);
	TestEqual(TEXT("Body letter spacing 0.015em"), PersonalUISizes::Text(PersonalUISizes::EText::Body).LetterSpacing, 15);

	// 2026-11-29 (gvbz): all regular text 15 css px on a 21 css px line (it was 16/21 from 2026-11-27), and the value row 28. The names
	// that stay larger (the pack window's name, the Shortcut Menu's name, the tooltip title): bold 16/21.
	TestEqual(TEXT("The shared text size: 15 css px"), PersonalUISizes::TextCss, 15);
	TestEqual(TEXT("The names' size: 16 css px"), PersonalUISizes::NameCss, 16);
	TestEqual(TEXT("Its line: 21 css px"), PersonalUISizes::TextLineCss, 21);
	TestEqual(TEXT("A value row: 28 css px"), PersonalUISizes::ValueRowCss, 28);
	for (const PersonalUISizes::EText T : {PersonalUISizes::EText::Body, PersonalUISizes::EText::Button, PersonalUISizes::EText::Name})
	{
		TestEqual(FString::Printf(TEXT("%s takes the shared size"), PersonalUISizes::Text(T).Name), PersonalUISizes::Text(T).Css, PersonalUISizes::TextCss);
		TestEqual(FString::Printf(TEXT("%s takes the shared line"), PersonalUISizes::Text(T).Name), PersonalUISizes::Text(T).LineHeightCss, PersonalUISizes::TextLineCss);
	}
	TestEqual(TEXT("The other sizes stay: the title 17"), PersonalUISizes::Text(PersonalUISizes::EText::Title).Css, 17);
	TestEqual(TEXT("The other sizes stay: the caption 13"), PersonalUISizes::Text(PersonalUISizes::EText::Caption).Css, 13);
	TestTrue(TEXT("The body font spec: 15/21"), PersonalUIFonts::Body().Css == 15.f && PersonalUIFonts::Body().LineCss == 21.f && !PersonalUIFonts::Body().bBold);
	// Fixes before the merge (gvbz, 2026-12-01): a tooltip's title has the tooltip lines' size (it was 16/21); its face stays bold.
	TestTrue(TEXT("The tooltip title: bold 13/19"), PersonalUIFonts::TipTitle().Css == 13.f && PersonalUIFonts::TipTitle().LineCss == 19.f && PersonalUIFonts::TipTitle().bBold);
	TestTrue(TEXT("A font spec by default: the shared size"), PersonalUIFonts::FSpec().Css == 15.f && PersonalUIFonts::FSpec().LineCss == 21.f);
	TestTrue(TEXT("The other specs stay: headings 18/20, small 13/19, counts 12/13"), PersonalUIFonts::Section().Css == 18.f && PersonalUIFonts::Small().Css == 13.f && PersonalUIFonts::Count().Css == 12.f);
	// At 80, 90, 100, 110, 120.
	const int32 LinePx[] = {17, 19, 21, 23, 25}, RowPx[] = {22, 25, 28, 31, 34}, TablePx[] = {23, 26, 29, 32, 35};
	for (int32 I = 0; I < PersonalUITestSteps::NumSteps; ++I)
	{
		const int32 Step = PersonalUITestSteps::AllSteps[I];
		TestTrue(FString::Printf(TEXT("Slate size at %d%%: %.2f"), Step, 15.f * 0.75f * Step / 100.f), FMath::IsNearlyEqual(PersonalUISizes::FontSize(PersonalUISizes::EText::Body) * Step / 100.f, 11.25f * Step / 100.f));
		TestEqual(FString::Printf(TEXT("The line at %d%%"), Step), PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Body, Step), LinePx[I]);
		TestEqual(FString::Printf(TEXT("The line (font spec) at %d%%"), Step), PersonalUIFonts::LineHeightPx(PersonalUIFonts::Body(), Step), LinePx[I]);
		TestEqual(FString::Printf(TEXT("A value row at %d%%"), Step), PersonalUISizes::CssPx(float(PersonalUISizes::ValueRowCss), Step), RowPx[I]);
		TestEqual(FString::Printf(TEXT("A table row (the line and 8) at %d%%"), Step), PersonalUISizes::CssPx(float(PersonalUISizes::TextLineCss) + 8.f, Step), TablePx[I]);
	}
	return true;
}

// manifest.json, every piece at every step, the font, and a missing file.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIThemeStyleTest, "ACE.Personal.UI.Theme.Style",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIThemeStyleTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIThemeTests;
	FScaleFixture Scale;
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	FPersonalUIStyle::SetDataDirForTests(FString());
	ON_SCOPE_EXIT { FPersonalUIStyle::SetDataDirForTests(FString()); };
	Style.ResetErrors();

	TestEqual(TEXT("44 baked pieces"), FPersonalUIStyle::BakedPieces().Num(), 44);
	for (const TCHAR* Name : FPersonalUIStyle::BakedPieces())
	{
		const FPersonalUIStyle::FPiece* Piece = Style.FindPiece(Name);
		if (!TestNotNull(FString::Printf(TEXT("manifest.json lists %s"), Name), Piece))
		{
			continue;
		}
		// The baked sets (80, 100, 120 for Interface Scale; 140 and 160 for the Shortcut Menu's own scale).
		for (const int32 Step : PersonalUISizes::TextureSets)
		{
			TestTrue(FString::Printf(TEXT("%s has a size at %d%%"), Name, Step), Piece->Steps.Contains(Step));
		}
	}
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		TestEqual(FString::Printf(TEXT("Loaded %d%%"), Step), Style.LoadedStep(), Step);
		for (const TCHAR* Name : FPersonalUIStyle::BakedPieces())
		{
			TestFalse(FString::Printf(TEXT("%s at %d%% is read"), Name, Step), Style.IsFallback(Name));
			const FIntPoint Size = Style.SizePx(Name);
			// The listed size of the set it is drawn from, or its resampled size between the made steps.
			TestTrue(FString::Printf(TEXT("%s at %d%% has the listed size"), Name, Step), Size == Style.ManifestSizeAt(Name, Step));
		}
		const FSlateBrush* Frame = Style.GetBrush(TEXT("frame_thin"));
		TestTrue(FString::Printf(TEXT("Thin frame is nine-slice at %d%%"), Step), Frame->DrawAs == ESlateBrushDrawType::Box);
		const FPersonalUIStyle::FStepInfo& Info = Style.FindPiece(TEXT("frame_thin"))->Steps[Style.SetAt(TEXT("frame_thin"), Step)];
		TestTrue(FString::Printf(TEXT("Thin frame margins at %d%%"), Step), FMath::IsNearlyEqual(Frame->Margin.Left * Info.Size.X, Info.MarginsPx.Left, 1e-3f));
		TestTrue(FString::Printf(TEXT("Stone tiles at %d%%"), Step), Style.GetBrush(TEXT("tile_stone"))->Tiling == ESlateBrushTileType::Both);
	}
	TestEqual(TEXT("No errors with every file there"), Style.Errors().Num(), 0);

	// The window shadow (0 3px 8px rgba(0,0,0,.35)): nothing cut at the texture's edge, faint, and close to the window.
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		// A nine-slice is drawn from its set (the matching made step between them), with that set's pad.
		const int32 Set = Style.SetAt(TEXT("shadow_panel"), Step);
		const FString Where = FString::Printf(TEXT("shadow_panel at %d%%"), Step);
		const int32 Pad = Style.PadPx(TEXT("shadow_panel"));
		TestEqual(Where + TEXT(": pad is round(pad_css * set / 100)"), Pad, FMath::RoundToInt(Style.FindPiece(TEXT("shadow_panel"))->PadCss * Set / 100.f));
		FPicture Shadow;
		if (!TestTrue(Where + TEXT(" read"), LoadPng(FPersonalUIStyle::DataDir() / FString::Printf(TEXT("Textures/%d/shadow_panel.png"), Set), Shadow)))
		{
			continue;
		}
		const ShadowCheck::FResult R = ShadowCheck::OfTexture(Shadow, Pad, PersonalUISizes::CssPx(12.f, Set));
		TestEqual(Where + TEXT(": every pixel on the outer edge has alpha 0"), R.EdgeNonZero, 0);
		// The blur's last pixels (alpha 1 of 255, 0.4%) may lie a pixel past it; they leave any 8-bit ground of 127 or less per channel unchanged.
		TestTrue(Where + FString::Printf(TEXT(": nothing above alpha 1 more than 12 css px outside the window (%d pixels with alpha %d)"), R.BeyondLimit, R.BeyondLimitMaxAlpha),
			R.BeyondLimitMaxAlpha <= 1);
		TestTrue(Where + FString::Printf(TEXT(": no pixel darker than 26%% black (largest alpha %d of 255)"), R.MaxAlpha), R.MaxAlpha <= 66);
		AddInfo(FString::Printf(TEXT("%s: %dx%d, pad %d; reach outside the window left %d, top %d, right %d, bottom %d px (limit %d); largest alpha %d (%.1f%%); edge pixels with alpha %d"),
			*Where, Shadow.W, Shadow.H, Pad, R.Reach[0], R.Reach[1], R.Reach[2], R.Reach[3], PersonalUISizes::CssPx(12.f, Step), R.MaxAlpha, R.MaxAlpha * 100.f / 255.f, R.EdgeNonZero));
		// The other pieces with a pad, for the report only.
		for (const TCHAR* Name : FPersonalUIStyle::BakedPieces())
		{
			FPicture Piece;
			if (FCString::Strcmp(Name, TEXT("shadow_panel")) != 0 && Style.FindPiece(Name)->PadCss > 0.f
				&& LoadPng(FPersonalUIStyle::DataDir() / FString::Printf(TEXT("Textures/%d/%s.png"), Set, Name), Piece))
			{
				const int32 Edge = ShadowCheck::OfTexture(Piece, 0, 0).EdgeNonZero;
				if (Edge > 0)
				{
					AddInfo(FString::Printf(TEXT("%s at %d%%: %d edge pixels with alpha above 0 (largest %d)"), Name, Step, Edge, ShadowCheck::OfTexture(Piece, 0, 0).EdgeMaxAlpha));
				}
			}
		}
	}

	// The four forms: Log Off's action button is Ok, and its answer is Ok; the others as before.
	{
		PersonalUIScale::SetTestStep(120);
		const TCHAR* Expected[][2] = {
			{TEXT("ConfirmLogOff"), TEXT("Cancel|Ok")},
			{TEXT("ConfirmServer"), TEXT("Yes|No")},
			{TEXT("ConfirmMessage"), TEXT("OK")},
			{TEXT("ConfirmDeletePage"), TEXT("Cancel|Delete")},
		};
		for (const auto& E : Expected)
		{
			const FPersonalUIConfirmForm* Form = FPersonalUIConfirmForm::Find(E[0]);
			if (TestNotNull(FString::Printf(TEXT("Form %s"), E[0]), Form))
			{
				TestEqual(FString::Printf(TEXT("%s buttons"), E[0]), FString::Join(Form->Buttons, TEXT("|")), FString(E[1]));
			}
		}
		const FPersonalUIConfirmForm* LogOff = FPersonalUIConfirmForm::Find(TEXT("ConfirmLogOff"));
		if (LogOff)
		{
			TestEqual(TEXT("ConfirmLogOff title stays Log Off"), LogOff->Title, FString(TEXT("Log Off")));
			TestEqual(TEXT("ConfirmLogOff cancel answer"), LogOff->Cancel, FString(TEXT("Cancel")));
			TArray<FString> Answers;
			const TSharedRef<SPersonalUIConfirm> Confirm = SNew(SPersonalUIConfirm).Form(*LogOff)
				.OnAnswer(FOnPersonalUIConfirmAnswer::CreateLambda([&Answers](const FString& Button) { Answers.Add(Button); }));
			if (TestEqual(TEXT("ConfirmLogOff has two buttons"), Confirm->GetButtons().Num(), 2))
			{
				// Stage E5: shown as Ok, Cancel (the accepting button at the left).
				Confirm->GetButtons()[0]->Click();
				Confirm->GetButtons()[1]->Click();
			}
			Confirm->AnswerCancel();
			TestEqual(TEXT("ConfirmLogOff answers: Ok, Cancel, Cancel (Escape)"), FString::Join(Answers, TEXT("|")), FString(TEXT("Ok|Cancel|Cancel")));
		}
	}

	TestTrue(TEXT("Font loaded"), Style.IsFontLoaded());
	TestTrue(TEXT("Title is Bold"), Style.Font(PersonalUISizes::EText::Title).TypefaceFontName == FName(TEXT("Bold")));
	TestTrue(TEXT("Body is Regular"), Style.Font(PersonalUISizes::EText::Body).TypefaceFontName == FName(TEXT("Regular")));
	TestTrue(TEXT("Body size 11.25 (15 css px)"), FMath::IsNearlyEqual(Style.Font(PersonalUISizes::EText::Body).Size, 11.25f));
	TestEqual(TEXT("Body letter spacing"), Style.Font(PersonalUISizes::EText::Body).LetterSpacing, 15);

	// A copy of the 120% folder with one texture and the bold font missing.
	const FString Source = FPersonalUIStyle::DataDir();
	const FString Copy = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIMissing");
	IFileManager::Get().DeleteDirectory(*Copy, false, true);
	IFileManager::Get().Copy(*(Copy / TEXT("Textures/manifest.json")), *(Source / TEXT("Textures/manifest.json")));
	IFileManager::Get().Copy(*(Copy / TEXT("Font/Quattrocento-Regular.ttf")), *(Source / TEXT("Font/Quattrocento-Regular.ttf")));
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Source / TEXT("Textures/120/*.png")), true, false);
	for (const FString& File : Files)
	{
		if (File != TEXT("button_grey.png"))
		{
			IFileManager::Get().Copy(*(Copy / TEXT("Textures/120") / File), *(Source / TEXT("Textures/120") / File));
		}
	}
	AddExpectedErrorPlain(TEXT("button_grey.png; using a plain color"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedErrorPlain(TEXT("Quattrocento-Bold.ttf; using the engine's font"), EAutomationExpectedErrorFlags::Contains, 1);
	FPersonalUIStyle::SetDataDirForTests(Copy);
	Style.ResetErrors();
	PersonalUIScale::SetTestStep(120);
	TestTrue(TEXT("Missing texture: fallback"), Style.IsFallback(TEXT("button_grey")));
	TestNotNull(TEXT("Missing texture: a brush all the same"), Style.GetBrush(TEXT("button_grey")));
	TestNull(TEXT("Missing texture: a plain color"), Style.GetBrush(TEXT("button_grey"))->GetResourceObject());
	TestFalse(TEXT("Other pieces are read"), Style.IsFallback(TEXT("button_red")));
	TestFalse(TEXT("Its hover (a file of its own) is read"), Style.IsFallback(TEXT("button_grey_hover")));
	TestFalse(TEXT("Missing font: not loaded"), Style.IsFontLoaded());
	TestEqual(TEXT("Missing font: a font all the same"), Style.Font(PersonalUISizes::EText::Body).Size, 11.25f);
	const int32 Errors = Style.Errors().Num();
	TestEqual(TEXT("One error line per missing file (texture, font)"), Errors, 2);
	PersonalUIScale::SetTestStep(120);
	Style.SyncStep();
	TestEqual(TEXT("No more lines when used again"), Style.Errors().Num(), Errors);
	return true;
}

// The four ConfirmWindow forms at every step against the palette's pictures, Desktop UI Scale, and the buttons.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIThemePicturesTest, "ACE.Personal.UI.Theme.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIThemePicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIThemeTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FScaleFixture Scale;
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FString Out = PictureDir();
	TSharedPtr<FJsonObject> Rects;
	FString RectsJson;
	const bool bReferences = FFileHelper::LoadFileToString(RectsJson, *(ThemeDir() / TEXT("Reference/rects.json")))
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(RectsJson), Rects) && Rects.IsValid();
	if (!bReferences)
	{
		AddInfo(TEXT("The palette's reference pictures are not on this computer: drawing only."));
	}
	TArray<FString> Summary;
	Summary.Add(TEXT("step window | layout: largest difference (px) and the piece | lines client/reference | pixels outside text: mean difference, share > 24"));

	// The title's glyphs (its lit pixels, not its box) centered on the window within 1 px.
	auto CheckTitle = [&](const FString& Where, const FInk& Ink, const FIntRect& WindowRect)
	{
		if (!TestTrue(Where + TEXT(": title glyphs found"), Ink.Count > 0))
		{
			return;
		}
		const double WindowCenter = (WindowRect.Min.X + WindowRect.Max.X) / 2.0;
		const double Off = Ink.CenterX() - WindowCenter;
		Summary.Add(FString::Printf(TEXT("%s | title glyphs x %d..%d, center %.1f | window x %d..%d, center %.1f | off %+.1f"), *Where,
			Ink.MinX, Ink.MaxX, Ink.CenterX(), WindowRect.Min.X, WindowRect.Max.X, WindowCenter, Off));
		AddInfo(Summary.Last());
		TestTrue(FString::Printf(TEXT("%s: title glyphs centered on the window within 1 px (off %+.1f)"), *Where, Off), FMath::Abs(Off) <= 1.0);
	};

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		const int32 Margin = PersonalUISizes::CssPx(48.f, Step);
		for (const FPersonalUIConfirmForm& Form : FPersonalUIConfirmForm::TestForms())
		{
			const TSharedRef<SPersonalUIConfirm> Confirm = SNew(SPersonalUIConfirm).Form(Form);
			const TSharedRef<SWidget> Canvas = OnGround(Confirm);
			// Once large to find the window's size, then on the reference's canvas: the window with 48 css px around it.
			Render(Canvas, FIntPoint(1400, 900), 1.f);
			const FIntRect Window0 = RectOf(Confirm->GetWindow());
			const FIntPoint Size = Window0.Size() + FIntPoint(2 * Margin, 2 * Margin);
			const FPicture Client = Render(Canvas, Size, 1.f);
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, *Form.Name);
			TestTrue(FString::Printf(TEXT("%s at %d%% saved"), *Form.Name, Step), SavePng(Base + TEXT(".png"), Client));

			// The shadow under the window on the flat ground: nothing beyond 12 css px, and faint where only the shadow is drawn.
			{
				const FIntRect WindowRect = RectOf(Confirm->GetWindow());
				const FName FramePiece = Form.bFullFrame ? TEXT("frame_full") : TEXT("frame_thin");
				FPicture Frame;
				ShadowCheck::FFrameMask Mask;
				if (TestTrue(FString::Printf(TEXT("%s at %d%% read"), *FramePiece.ToString(), Step),
					LoadPng(PersonalUITestTextures::Png(FramePiece.ToString(), Step), Frame)))
				{
					const int32 FramePad = FPersonalUIStyle::Get().PadPx(FramePiece);
					Mask.Frame = &Frame;
					Mask.Drawn = FIntRect(WindowRect.Min - FIntPoint(FramePad, FramePad), WindowRect.Max + FIntPoint(FramePad, FramePad));
					Mask.Margins = FPersonalUIStyle::Get().FindPiece(FramePiece)->Steps[FPersonalUIStyle::Get().SetAt(FramePiece, Step)].MarginsPx;
				}
				const int32 Limit = PersonalUISizes::CssPx(12.f, Step);
				const FColor Ground = Client.At(0, 0);
				const ShadowCheck::FResult R = ShadowCheck::OfPicture(Client, WindowRect, Ground, Limit, Mask);
				const FString Where = FString::Printf(TEXT("%s at %d%%"), *Form.Name, Step);
				TestTrue(Where + TEXT(": the ground is #303034"), Ground == FColor(0x30, 0x30, 0x34, Ground.A));
				TestEqual(Where + FString::Printf(TEXT(": no pixel more than %d px (12 css px) outside the frame differs from the ground"), Limit), R.BeyondLimit, 0);
				TestTrue(Where + FString::Printf(TEXT(": where only the shadow is drawn, no pixel darker than 26%% black (%.1f%%)"), R.MaxDarkening * 100.0), R.MaxDarkening <= 0.26);
				TestEqual(Where + TEXT(": where only the shadow is drawn, no pixel brighter than the ground"), R.Brighter, 0);
				Summary.Add(FString::Printf(TEXT("%d %s | shadow: differs from the ground up to left %d, top %d, right %d, bottom %d px (limit %d); beyond the limit %d; darkest where only the shadow is drawn %.1f%%"),
					Step, *Form.Name, R.Reach[0], R.Reach[1], R.Reach[2], R.Reach[3], Limit, R.BeyondLimit, R.MaxDarkening * 100.0));
				AddInfo(Summary.Last());
			}

			// The title's glyphs: this picture against the same window with a blank title.
			if (!Form.Title.IsEmpty())
			{
				FPersonalUIConfirmForm Blank = Form;
				Blank.Title = TEXT(" ");
				const TSharedRef<SPersonalUIConfirm> BlankConfirm = SNew(SPersonalUIConfirm).Form(Blank);
				const FPicture Without = Render(OnGround(BlankConfirm), Size, 1.f);
				const FIntRect WindowRect = RectOf(Confirm->GetWindow());
				const FString Where = FString::Printf(TEXT("%d %s"), Step, *Form.Name);
				TestTrue(Where + TEXT(": the window with a blank title in the same place"), RectOf(BlankConfirm->GetWindow()) == WindowRect);
				CheckTitle(Where, InkBetween(Client, Without, RectOf(Confirm->GetWindow()->GetTitleBar())), WindowRect);
			}

			if (PersonalUIWholePicture::Compared(Step))
			{
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Form.Name, Client, Base);
			}
			if (PersonalUIWholePicture::At(Step))
			{
				// Interface Scale fixes: no palette rectangles at this step.
				continue;
			}
			FPicture Reference;
			if (!bReferences || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, *Form.Name), Reference))
			{
				continue;
			}
			// Pair: reference left, client right.
			FPicture Pair;
			const int32 Gap = 16;
			Pair.W = Reference.W + Gap + Client.W;
			Pair.H = FMath::Max(Reference.H, Client.H);
			Pair.Pixels.Init(FColor(16, 16, 18, 255), Pair.W * Pair.H);
			for (int32 Y = 0; Y < Reference.H; ++Y) for (int32 X = 0; X < Reference.W; ++X) Pair.Pixels[Y * Pair.W + X] = Reference.At(X, Y);
			for (int32 Y = 0; Y < Client.H; ++Y) for (int32 X = 0; X < Client.W; ++X) Pair.Pixels[Y * Pair.W + Reference.W + Gap + X] = Client.At(X, Y);
			SavePng(Base + TEXT("_pair.png"), Pair);

			// Layout against rects.json.
			const TSharedPtr<FJsonObject>* StepObject = nullptr;
			const TSharedPtr<FJsonObject>* WindowObject = nullptr;
			if (!Rects->TryGetObjectField(FString::FromInt(Step), StepObject) || !(*StepObject)->TryGetObjectField(Form.Name, WindowObject))
			{
				AddError(FString::Printf(TEXT("rects.json has no %s at %d%%"), *Form.Name, Step));
				continue;
			}
			TArray<TPair<FString, FIntRect>> Pieces;
			TArray<TPair<FString, FRefRect>> Refs;
			auto Add = [&](const TCHAR* Key, const TArray<TSharedPtr<SWidget>>& Widgets)
			{
				const TArray<FRefRect> R = RefRects(*WindowObject, Key);
				TestEqual(FString::Printf(TEXT("%s at %d%%: number of '%s'"), *Form.Name, Step, Key), Widgets.Num(), R.Num());
				for (int32 I = 0; I < FMath::Min(R.Num(), Widgets.Num()); ++I)
				{
					Pieces.Add({FString::Printf(TEXT("%s%s"), Key, R.Num() > 1 ? *FString::Printf(TEXT(" %d"), I + 1) : TEXT("")), RectOf(Widgets[I])});
					Refs.Add({Pieces.Last().Key, R[I]});
				}
			};
			const TSharedPtr<SPersonalUIWindow> Window = Confirm->GetWindow();
			Add(TEXT("window"), {Window});
			Add(TEXT("titlebar"), Window->GetTitleBar() ? TArray<TSharedPtr<SWidget>>{Window->GetTitleBar()} : TArray<TSharedPtr<SWidget>>());
			Add(TEXT("title"), Window->GetTitleBox() ? TArray<TSharedPtr<SWidget>>{Window->GetTitleBox()} : TArray<TSharedPtr<SWidget>>());
			Add(TEXT("close"), Window->GetCloseButton() ? TArray<TSharedPtr<SWidget>>{Window->GetCloseButton()} : TArray<TSharedPtr<SWidget>>());
			Add(TEXT("text"), {Confirm->GetTextBox()});
			TArray<TSharedPtr<SWidget>> Buttons;
			for (const TSharedPtr<SPersonalUIButton>& B : Confirm->GetButtons())
			{
				Buttons.Add(B);
			}
			Add(TEXT("buttons"), Buttons);
			double Worst = 0;
			FString WorstPiece;
			for (int32 I = 0; I < Pieces.Num(); ++I)
			{
				const FIntRect& C = Pieces[I].Value;
				const FRefRect& R = Refs[I].Value;
				const double D[] = {C.Min.X - R.X, C.Min.Y - R.Y, C.Width() - R.W, C.Height() - R.H};
				for (const double V : D)
				{
					if (FMath::Abs(V) > Worst)
					{
						Worst = FMath::Abs(V);
						WorstPiece = Pieces[I].Key;
					}
				}
				TestTrue(FString::Printf(TEXT("%s at %d%%: %s within 2 px (client %d,%d %dx%d, reference %.1f,%.1f %.1fx%.1f)"), *Form.Name, Step, *Pieces[I].Key,
					C.Min.X, C.Min.Y, C.Width(), C.Height(), R.X, R.Y, R.W, R.H), FMath::Abs(D[0]) <= 2 && FMath::Abs(D[1]) <= 2 && FMath::Abs(D[2]) <= 2 && FMath::Abs(D[3]) <= 2);
			}
			const TArray<FRefRect> RefText = RefRects(*WindowObject, TEXT("text"));
			const int32 LineClient = FMath::RoundToInt(RectOf(Confirm->GetTextBox()).Height() / float(PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Body, Step)));
			const int32 LineRef = RefText.Num() ? FMath::RoundToInt(RefText[0].H / (20.0 * Step / 100.0)) : 0;
			TestEqual(FString::Printf(TEXT("%s at %d%%: lines of text"), *Form.Name, Step), LineClient, LineRef);

			// Pixels outside the text: the title, the text block and each button's label are left out.
			TArray<FIntRect> TextAreas;
			int32 ButtonIndex = 0;
			auto Grow = [](const FIntRect& R, int32 By) { return FIntRect(R.Min - FIntPoint(By, By), R.Max + FIntPoint(By, By)); };
			auto FromRef = [](const FRefRect& R) { return FIntRect(FMath::FloorToInt(R.X), FMath::FloorToInt(R.Y), FMath::CeilToInt(R.X + R.W), FMath::CeilToInt(R.Y + R.H)); };
			for (int32 I = 0; I < Pieces.Num(); ++I)
			{
				if (Pieces[I].Key == TEXT("title") || Pieces[I].Key == TEXT("text"))
				{
					TextAreas.Add(Grow(Pieces[I].Value, 2));
					TextAreas.Add(Grow(FromRef(Refs[I].Value), 2));
				}
				else if (Pieces[I].Key.StartsWith(TEXT("buttons")))
				{
					// The label: its line box in the middle of the button, as wide as the text.
					const TArray<FString> Shown = Form.ShownButtons();
				const int32 LabelW = TextWidthPx(Shown.IsValidIndex(ButtonIndex) ? Shown[ButtonIndex] : FString(), Step) + 4;
					++ButtonIndex;
					const int32 Line = PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Button, Step) + 4;
					for (const FIntRect& B : {Pieces[I].Value, FromRef(Refs[I].Value)})
					{
						const FIntPoint Center = B.Min + B.Size() / 2;
						const int32 Half = FMath::Min(B.Width() / 2 - PersonalUISizes::Px(ESize::ButtonFrame, Step) - 1, LabelW / 2);
						TextAreas.Add(FIntRect(Center.X - Half, Center.Y - Line / 2, Center.X + Half, Center.Y + Line / 2 + 2));
					}
				}
			}
			double Sum = 0;
			int64 Count = 0, Over = 0;
			for (int32 Y = 0; Y < FMath::Min(Client.H, Reference.H); ++Y)
			{
				for (int32 X = 0; X < FMath::Min(Client.W, Reference.W); ++X)
				{
					const FIntPoint P(X, Y);
					if (TextAreas.ContainsByPredicate([&P](const FIntRect& R) { return R.Contains(P); }))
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
			const double Mean = Count ? Sum / Count : 0, Share = Count ? double(Over) / Count : 0;
			Summary.Add(FString::Printf(TEXT("%d %s | %.1f (%s) | %d/%d | %.2f, %.2f%% | client %dx%d, reference %dx%d"), Step, *Form.Name, Worst, *WorstPiece,
				LineClient, LineRef, Mean, Share * 100.0, Client.W, Client.H, Reference.W, Reference.H));
			AddInfo(Summary.Last());

			// The ground's color (stage D1): the mean of each channel over the body (inside the frame, below the title bar),
			// the text and the buttons left out with 4 css px around them, each picture over its own body. These references draw the
			// body fade of a short body as CSS did before the 2026-11-25 rule (stops not scaled), so the brightness differs: the color
			// is compared at the reference's brightness, within 1 level per channel; the raw means are reported.
			{
				const int32 Around = PersonalUISizes::CssPx(4.f, Step);
				TArray<FIntRect> SkipClient, SkipRef;
				for (int32 I = 0; I < Pieces.Num(); ++I)
				{
					if (Pieces[I].Key == TEXT("text") || Pieces[I].Key.StartsWith(TEXT("buttons")))
					{
						SkipClient.Add(Grow(Pieces[I].Value, Around));
						SkipRef.Add(Grow(FromRef(Refs[I].Value), Around));
					}
				}
				// Both bodies the same way: the window inside its frame, from the title bar's foot (or the frame) down.
				const FIntRect ClientWindow = RectOf(Window);
				const int32 FrameClient = PersonalUISizes::Px(Form.bFullFrame ? ESize::FrameFull : ESize::FrameThin, Step);
				const int32 TopClient = Window->GetTitleBar() ? RectOf(Window->GetTitleBar()).Max.Y : ClientWindow.Min.Y + FrameClient;
				const FIntRect ClientBody(ClientWindow.Min.X + FrameClient, TopClient, ClientWindow.Max.X - FrameClient, ClientWindow.Max.Y - FrameClient);
				const TArray<FRefRect> RefWindow = RefRects(*WindowObject, TEXT("window"));
				const TArray<FRefRect> RefTitle = RefRects(*WindowObject, TEXT("titlebar"));
				// Chrome keeps the frame's fractions (4.8 px at 120%).
				const double FrameRef = (Form.bFullFrame ? 6.0 : 4.0) * Step / 100.0;
				FIntRect RefBody;
				if (RefWindow.Num() == 1)
				{
					const FRefRect& R = RefWindow[0];
					const double Top = RefTitle.Num() ? RefTitle[0].Y + RefTitle[0].H : R.Y + FrameRef;
					RefBody = FIntRect(FMath::RoundToInt(R.X + FrameRef), FMath::RoundToInt(Top), FMath::RoundToInt(R.X + R.W - FrameRef), FMath::RoundToInt(R.Y + R.H - FrameRef));
				}
				const PersonalUIGroundCheck::FMean Ours = PersonalUIGroundCheck::Mean(Client, ClientBody, SkipClient);
				const PersonalUIGroundCheck::FMean Theirs = PersonalUIGroundCheck::Mean(Reference, RefBody, SkipRef);
				const PersonalUIGroundCheck::FMean Scaled = Ours.ScaledTo(Theirs);
				const double Largest = Scaled.LargestDiff(Theirs);
				Summary.Add(FString::Printf(TEXT("%d %s | ground over the body outside the text and buttons: client %s, reference %s; client at the reference's brightness %s, largest difference %.2f"),
					Step, *Form.Name, *Ours.ToString(), *Theirs.ToString(), *Scaled.ToString(), Largest));
				AddInfo(Summary.Last());
				if (TestTrue(FString::Printf(TEXT("%s at %d%%: ground measured"), *Form.Name, Step), Ours.Count > 0 && Theirs.Count > 0))
				{
					TestTrue(FString::Printf(TEXT("%s at %d%%: the ground's color, at the reference's brightness, within 1 level of the reference (client %s, reference %s)"),
						*Form.Name, Step, *Scaled.ToString(), *Theirs.ToString()), Largest <= 1.0);
				}
			}
		}
	}

	// Desktop UI Scale: the same pixels at 100% and 150%.
	{
		PersonalUIScale::SetTestStep(120);
		const TSharedRef<SPersonalUIConfirm> Confirm = SNew(SPersonalUIConfirm).Form(*FPersonalUIConfirmForm::Find(TEXT("ConfirmLogOff")));
		const TSharedRef<SWidget> Canvas = OnGround(Confirm);
		const FIntPoint Size(606, 294);
		const FPicture At100 = Render(Canvas, Size, 1.f);
		const FIntRect Window100 = RectOf(Confirm->GetWindow());
		const FPicture At150 = Render(Canvas, Size, 1.5f);
		const FIntRect Window150 = RectOf(Confirm->GetWindow());
		int32 Differ = 0;
		for (int32 I = 0; I < At100.Pixels.Num(); ++I)
		{
			Differ += At100.Pixels[I] != At150.Pixels[I] ? 1 : 0;
		}
		SavePng(Out / TEXT("ConfirmLogOff_120_desktop150.png"), At150);
		TestTrue(TEXT("Desktop UI Scale 150%: the window in the same place and size"), Window150 == Window100);
		TestEqual(TEXT("Desktop UI Scale 100% and 150% give the same pixels"), Differ, 0);
		Summary.Add(FString::Printf(TEXT("Desktop UI Scale 100%% vs 150%%, ConfirmLogOff at 120%%: %d pixels differ; window %s vs %s"), Differ, *Window100.ToString(), *Window150.ToString()));
	}

	// At every step, for review: every button piece, and the title bar's close and minimize buttons, in their ready, hover and
	// held looks (left to right).
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		const TCHAR* LookNames[] = {TEXT("Ready"), TEXT("Hover"), TEXT("Held")};
		const EPersonalUIButtonState States[] = {EPersonalUIButtonState::Ready, EPersonalUIButtonState::Hover, EPersonalUIButtonState::Pressed};
		const EPersonalUIPressLook Looks[] = {EPersonalUIPressLook::Ready, EPersonalUIPressLook::Hover, EPersonalUIPressLook::Held};
		// Room for the hover glow (its pad, 14 css px) between the pieces and around them.
		const float Gap = PersonalUIScale::Units(ESize::Space6);
		const int32 Margin = PersonalUISizes::CssPx(24.f, Step);
		auto Picture = [&](const TSharedRef<SWidget>& Content)
		{
			const TSharedRef<SWidget> Canvas = OnGround(Content);
			Render(Canvas, FIntPoint(2000, 1200), 1.f);
			const FVector2D Desired = Content->GetDesiredSize() * (Step / 100.0);
			return Render(Canvas, FIntPoint(FMath::CeilToInt(Desired.X - 0.01) + 2 * Margin, FMath::CeilToInt(Desired.Y - 0.01) + 2 * Margin), 1.f);
		};
		auto Draw = [&](const TSharedRef<SWidget>& Content, const FString& Name)
		{
			const FPicture Drawn = Picture(Content);
			TestTrue(FString::Printf(TEXT("%s saved"), *Name), SavePng(Out / Name, Drawn));
			return Drawn;
		};
		// Small windows side by side, and the same windows with blank titles to find the titles' glyphs.
		struct FSmallWindow
		{
			FString Title;
			bool bClose = false;
			bool bMinimize = false;
			int32 InsidePx = 0;
			TOptional<EPersonalUIPressLook> Look;
		};
		auto Strip = [&](const TArray<FSmallWindow>& Specs, bool bBlank, TArray<TSharedPtr<SPersonalUIWindow>>& OutWindows)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 I = 0; I < Specs.Num(); ++I)
			{
				TSharedPtr<SPersonalUIWindow> Window;
				Row->AddSlot().AutoWidth().Padding(I ? PersonalUIScale::Units(Margin) : 0.f, 0.f, 0.f, 0.f)
				[
					SAssignNew(Window, SPersonalUIWindow).Title(FText::FromString(bBlank ? FString(TEXT(" ")) : Specs[I].Title))
					.bClose(Specs[I].bClose).bMinimize(Specs[I].bMinimize).ForceButtonLook(Specs[I].Look)
					.InsideWidthPx(Specs[I].InsidePx)
					[
						SNew(SBox).HeightOverride(PersonalUIScale::Units(ESize::Space6))
					]
				];
				OutWindows.Add(Window);
			}
			return Row;
		};
		auto CheckStripTitles = [&](const TArray<FSmallWindow>& Specs, const FPicture& Drawn, const TArray<TSharedPtr<SPersonalUIWindow>>& Windows, const FString& Name)
		{
			TArray<TSharedPtr<SPersonalUIWindow>> BlankWindows;
			const FPicture Without = Picture(Strip(Specs, true, BlankWindows));
			TestTrue(Name + TEXT(": the strip with blank titles has the same size"), Without.W == Drawn.W && Without.H == Drawn.H);
			TArray<FInk> Inks;
			for (int32 I = 0; I < Windows.Num(); ++I)
			{
				const FIntRect WindowRect = RectOf(Windows[I]);
				TestTrue(FString::Printf(TEXT("%s window %d: the same place with a blank title"), *Name, I + 1), RectOf(BlankWindows[I]) == WindowRect);
				Inks.Add(InkBetween(Drawn, Without, RectOf(Windows[I]->GetTitleBar())));
			}
			return Inks;
		};

		// Red, red low-profile, grey, grey low-profile, menu (the bake has no low-profile menu face).
		const TPair<EPersonalUIButtonColor, bool> Pieces[] = {
			{EPersonalUIButtonColor::Red, false}, {EPersonalUIButtonColor::Red, true},
			{EPersonalUIButtonColor::Grey, false}, {EPersonalUIButtonColor::Grey, true},
			{EPersonalUIButtonColor::Menu, false}};
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		for (int32 P = 0; P < UE_ARRAY_COUNT(Pieces); ++P)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 I = 0; I < 3; ++I)
			{
				Row->AddSlot().AutoWidth().Padding(I ? Gap : 0.f, P ? Gap : 0.f, 0.f, 0.f)
					[SNew(SPersonalUIButton).Text(FText::FromString(LookNames[I])).Color(Pieces[P].Key).bLow(Pieces[P].Value).ForceState(States[I])];
			}
			Rows->AddSlot().AutoHeight()[Row];
		}
		Draw(Rows, FString::Printf(TEXT("Buttons_%d.png"), Step));

		// A button that waits for an entry looks exactly as the same button not available: the face and the label.
		for (const TPair<EPersonalUIButtonColor, bool>& Piece : Pieces)
		{
			auto Button = [&Piece](bool bWaiting, bool bEnabled)
			{
				const TSharedRef<SPersonalUIButton> B = SNew(SPersonalUIButton).Text(FText::FromString(TEXT("Create"))).Color(Piece.Key).bLow(Piece.Value).bWaiting(bWaiting);
				B->SetEnabled(bEnabled);
				return B;
			};
			const FPicture Waiting = Picture(Button(true, true)), Disabled = Picture(Button(false, false)), Ready = Picture(Button(false, true));
			const FString Name = FString::Printf(TEXT("%d%%, %s"), Step, *SPersonalUIButton::BrushName(Piece.Key, Piece.Value, EPersonalUIButtonState::Ready).ToString());
			TestTrue(Name + TEXT(": waiting looks as not available"), Waiting.W == Disabled.W && Waiting.H == Disabled.H && Waiting.Pixels == Disabled.Pixels);
			TestFalse(Name + TEXT(": and not as available"), Waiting.Pixels == Ready.Pixels);
		}

		// A small window per look, with both window buttons in it; each title centered on its window.
		{
			TArray<FSmallWindow> Specs;
			for (int32 I = 0; I < 3; ++I)
			{
				Specs.Add({LookNames[I], true, true, PersonalUISizes::CssPx(200.f, Step), Looks[I]});
			}
			TArray<TSharedPtr<SPersonalUIWindow>> Windows;
			const FString Name = FString::Printf(TEXT("WindowButtons_%d.png"), Step);
			const FPicture Drawn = Draw(Strip(Specs, false, Windows), Name);
			const TArray<FInk> Inks = CheckStripTitles(Specs, Drawn, Windows, Name);
			for (int32 I = 0; I < Inks.Num(); ++I)
			{
				CheckTitle(FString::Printf(TEXT("%d WindowButtons %s"), Step, LookNames[I]), Inks[I], RectOf(Windows[I]));
			}
		}

		// Titles that are too long to be centered: no window buttons (centered); close and minimize with a title that is moved
		// left to clear them; close with a title that is cut. The widths come from the title's own width at the step.
		{
			const int32 Pad = PersonalUISizes::Px(ESize::TitleBarPadding, Step);
			const int32 Button = PersonalUISizes::Px(ESize::WindowButton, Step);
			const int32 TitleGap = PersonalUISizes::Px(ESize::Space2, Step);
			const int32 Space = PersonalUISizes::Px(ESize::WindowButtonSpace, Step);
			const FString Long = TEXT("Character Information");
			int32 TitleW = 0;
			{
				TArray<TSharedPtr<SPersonalUIWindow>> Probe;
				Picture(Strip({{Long, false, false, PersonalUISizes::CssPx(400.f, Step), {}}}, false, Probe));
				TitleW = FMath::CeilToInt(Probe[0]->GetTitleText()->GetDesiredSize().X * (Step / 100.0) - 0.01);
			}
			const int32 ClearTwo = Space + 2 * Button + TitleGap + Pad;
			const int32 ClearOne = Space + Button + Pad;
			const TArray<FSmallWindow> Specs = {
				{TEXT("Title"), false, false, PersonalUISizes::CssPx(200.f, Step), {}},
				{Long, true, true, TitleW + Pad + ClearTwo + (ClearTwo - Pad) / 2, {}},
				{Long, true, false, TitleW, {}}};
			TArray<TSharedPtr<SPersonalUIWindow>> Windows;
			const FString Name = FString::Printf(TEXT("WindowTitles_%d.png"), Step);
			const FPicture Drawn = Draw(Strip(Specs, false, Windows), Name);
			const TArray<FInk> Inks = CheckStripTitles(Specs, Drawn, Windows, Name);
			if (Inks.Num() == 3)
			{
				CheckTitle(FString::Printf(TEXT("%d WindowTitles no buttons"), Step), Inks[0], RectOf(Windows[0]));
				for (int32 I = 1; I < 3; ++I)
				{
					const FIntRect Bar = RectOf(Windows[I]->GetTitleBar());
					const FIntRect Text = RectOf(Windows[I]->GetTitleText());
					const int32 Clear = I == 1 ? ClearTwo : ClearOne;
					const int32 Limit = Bar.Max.X - Clear;
					const FString Where = FString::Printf(TEXT("%d WindowTitles %s"), Step, I == 1 ? TEXT("moved left") : TEXT("cut"));
					Summary.Add(FString::Printf(TEXT("%s | title %d px wide, bar x %d..%d | text box x %d..%d | glyphs x %d..%d | right limit %d (buttons and side padding)"),
						*Where, TitleW, Bar.Min.X, Bar.Max.X, Text.Min.X, Text.Max.X, Inks[I].MinX, Inks[I].MaxX, Limit));
					AddInfo(Summary.Last());
					TestTrue(Where + TEXT(": the text box ends at the limit within 1 px"), FMath::Abs(Text.Max.X - Limit) <= 1);
					TestTrue(Where + TEXT(": the glyphs stay left of the limit"), Inks[I].Count > 0 && Inks[I].MaxX < Limit);
					if (I == 1)
					{
						TestTrue(Where + TEXT(": not cut"), FMath::Abs(Text.Width() - TitleW) <= 1);
					}
					else
					{
						TestTrue(Where + TEXT(": cut from the side padding"), FMath::Abs(Text.Min.X - (Bar.Min.X + Pad)) <= 1 && Text.Width() < TitleW);
					}
				}
			}
		}

		// The close button's mark centered across its button in each look: the baked image against the empty button of the same
		// look. Up and down it is reported only: the bake draws the × as the palette does, its glyph a little below the middle
		// (held: 2 css px lower by design).
		{
			FPersonalUIStyle& Style = FPersonalUIStyle::Get();
			const int32 Button = PersonalUISizes::Px(ESize::WindowButton, Step);
			const TCHAR* MarkPieces[3][2] = {{TEXT("winbtn_close"), TEXT("winbtn")}, {TEXT("winbtn_close_hover"), TEXT("winbtn_hover")}, {TEXT("winbtn_close_held"), TEXT("winbtn_held")}};
			for (int32 I = 0; I < 3; ++I)
			{
				FPicture Mark, Empty;
				// The pictures as drawn at the step (resampled between the made steps).
				if (!TestTrue(FString::Printf(TEXT("%s and %s at %d%% read"), MarkPieces[I][0], MarkPieces[I][1], Step),
					LoadPng(PersonalUITestTextures::Png(MarkPieces[I][0], Step), Mark) && LoadPng(PersonalUITestTextures::Png(MarkPieces[I][1], Step), Empty)))
				{
					continue;
				}
				const int32 Pad = Style.PadPx(MarkPieces[I][0]);
				TestEqual(FString::Printf(TEXT("%s at %d%%: the same pad as %s"), MarkPieces[I][0], Step, MarkPieces[I][1]), Style.PadPx(MarkPieces[I][1]), Pad);
				const FInk Ink = InkBetween(Mark, Empty, FIntRect(Pad, Pad, Pad + Button, Pad + Button), true);
				const double Center = Button / 2.0;
				const int32 Lower = I == 2 ? PersonalUISizes::CssPx(2.f, Step) : 0;
				const double Dx = Ink.CenterX() - Pad - Center, Dy = Ink.CenterY() - Pad - Center - Lower;
				const FString Where = FString::Printf(TEXT("%d close mark %s"), Step, LookNames[I]);
				Summary.Add(FString::Printf(TEXT("%s | mark x %d..%d, y %d..%d in a %d px button at %d | off x %+.1f, y %+.1f%s"), *Where,
					Ink.MinX - Pad, Ink.MaxX - Pad, Ink.MinY - Pad, Ink.MaxY - Pad, Button, Pad, Dx, Dy, Lower ? *FString::Printf(TEXT(" (after %d px lower)"), Lower) : TEXT("")));
				AddInfo(Summary.Last());
				TestTrue(Where + TEXT(": found"), Ink.Count > 0);
				TestTrue(Where + TEXT(": centered across the button within 1 px"), Ink.Count > 0 && FMath::Abs(Dx) <= 1.0);
			}
		}
	}

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		Summary.Add(FString::Printf(TEXT("Font height at %d%%: body %d px (line %d, glyphs moved down %d), title %d px (line %d), button %d px"), Step,
			Style.NaturalHeightPx(PersonalUISizes::EText::Body, Step), PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Body, Step), Style.HalfLeadingPx(PersonalUISizes::EText::Body, Step),
			Style.NaturalHeightPx(PersonalUISizes::EText::Title, Step), PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Title, Step), Style.NaturalHeightPx(PersonalUISizes::EText::Button, Step)));
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("summary.txt")));
	AddInfo(FString::Printf(TEXT("Pictures in %s"), *Out));
	return true;
}
#endif
