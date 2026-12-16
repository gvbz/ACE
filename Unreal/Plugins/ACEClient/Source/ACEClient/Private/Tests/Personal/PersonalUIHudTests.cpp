#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestTextures.h"
#include "Tests/Personal/PersonalUICornerCheck.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIPlacedRect.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "Brushes/SlateColorBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Engine/TextureRenderTarget2D.h"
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
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEInputBindings.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "Protocol/ACEBinaryWriter.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUILayoutResolver.h"
#include "UI/ACEUIResourceResolver.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalUICharacter.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIHudCombat.h"
#include "Personal/UI/PersonalUIHudWidgets.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIPressMove.h"
#include "Input/Events.h"

/**
 * New interface, stage F run 1 (2026-11-29): the pieces during play (PersonalUIHud.h), their pictures against the palette's references
 * (Reference/<step>/<name>.png with hud_rects.json), and the Keybinds side items measured on the page. The picture helpers are copies
 * of the Settings tests' ones, in this file's own namespace. Run 2 (2026-11-29): the combat bar and the jump meter (PersonalUIHudCombat.h).
 */
namespace PersonalUIHudTests
{
	using namespace PersonalUIHud;

	int32 Css(float V, int32 Step)
	{
		return PersonalUISizes::CssPx(V, Step);
	}

	FACEActiveEnchantment Ench(int32 Spell, int32 Category, int32 Power, bool bBeneficial, float Duration, float Start = 0.f, double Received = 100.0)
	{
		FACEActiveEnchantment E;
		E.SpellId = Spell;
		E.SpellCategory = Category;
		E.PowerLevel = Power;
		E.bBeneficial = bBeneficial;
		E.Duration = Duration;
		E.StartTime = Start;
		E.ReceivedAt = Received;
		return E;
	}

	/** A settings file and a windows' file of the test's own, the new interface on, and the stand-ins put back at the end. */
	struct FHudFixture
	{
		FString PreviousIni;
		FConfigFile File;

		explicit FHudFixture(const TCHAR* Name)
		{
			PreviousIni = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".ini"));
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			IFileManager::Get().Delete(*(FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".hud.json"))), false, true, true);
			IFileManager::Get().Delete(*(FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".windows.json"))), false, true, true);
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".windows.json")));
			SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".hud.json")));
			FPersonalUIStyle::SetDataDirForTests(FString());
			FPersonalNewInterface::SetActive(true);
			RegisterReplaced();
			RegisterTakeovers();
		}

		~FHudFixture()
		{
			CloseEffects(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::SetSavePathForTests(FString());
			SetSavePathForTests(FString());
			SetCharacterForTests(FString());
			SetVitalsForTests({});
			SetShowNumbersForTests({});
			SetIndicatorsForTests({});
			SetEnchantmentsForTests({});
			SetSpellTextForTests(nullptr);
			SetShowTimesForTests({});
			SetLinkStatusForTests({});
			SetHoverNameOnForTests({});
			SetBinderForTests(nullptr);
			SetAskForTests(nullptr);
			ClearClicksForTests();
			Notices().Reset();
			PersonalUIHudCombat::SetStateForTests({});
			PersonalUIHudCombat::ClearActionsForTests();
			UnregisterTakeovers();
			UnregisterReplaced();
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
			GGameUserSettingsIni = PreviousIni;
		}
	};

	// --- Slate's input path (a copy of the Settings fixes' scene) --------------------------------------------------------------

	struct FHitScene
	{
		TSharedRef<SVirtualWindow> Window;
		FHittestGrid Grid;
		FIntPoint Size;
		TOptional<FWidgetAndPointer> Handler;

		FHitScene(const TSharedRef<SWidget>& Content, FIntPoint InSize)
			: Window(SNew(SVirtualWindow).Size(FVector2D(InSize)))
			, Size(InSize)
		{
			Window->SetContent(Content);
		}

		void Paint()
		{
			PaintOnce();
			PaintOnce();
		}

		/** One frame: the prepass, then the paint (what a frame of a drag shows). */
		void PaintOnce()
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

		static FPointerEvent Event(FIntPoint P, FKey Button, bool bHeld)
		{
			const FVector2D At = FVector2D(P) + FVector2D(0.5, 0.5);
			TSet<FKey> Pressed;
			if (bHeld)
			{
				Pressed.Add(EKeys::LeftMouseButton);
			}
			return FPointerEvent(0, At, At, Pressed, Button, 0.f, FModifierKeysState());
		}

		static bool IsWindowWidget(const SWidget& Widget)
		{
			return Widget.GetType() == FName(TEXT("SVirtualWindow")) || Widget.GetType() == FName(TEXT("SWindow"));
		}

		/** A left press routed as Slate routes it (preview, then the bubble from the deepest widget). The widget that took it. */
		TSharedPtr<SWidget> Press(FIntPoint P)
		{
			Paint();
			const TArray<FWidgetAndPointer> Path = Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false);
			const FPointerEvent Down = Event(P, EKeys::LeftMouseButton, true);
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
					Handler = Path[I];
					return Path[I].Widget;
				}
			}
			Handler.Reset();
			return nullptr;
		}

		void Move(FIntPoint P)
		{
			if (Handler.IsSet())
			{
				Handler->Widget->OnMouseMove(Handler->Geometry, Event(P, EKeys::Invalid, true));
			}
		}

		void Release(FIntPoint P)
		{
			if (Handler.IsSet())
			{
				const FWidgetAndPointer H = Handler.GetValue();
				Handler.Reset();
				H.Widget->OnMouseButtonUp(H.Geometry, Event(P, EKeys::LeftMouseButton, false));
			}
		}

		TSharedPtr<SWidget> Click(FIntPoint P)
		{
			const TSharedPtr<SWidget> Took = Press(P);
			Release(P);
			Paint();
			return Took;
		}

		/** Hovered as Slate marks it (OnMouseEnter along the path under the point). */
		void Hover(FIntPoint P)
		{
			Paint();
			const TArray<FWidgetAndPointer> Path = Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false);
			for (const FWidgetAndPointer& Each : Path)
			{
				Each.Widget->OnMouseEnter(Each.Geometry, Event(P, EKeys::Invalid, false));
			}
		}
	};

	/**
	 * 2026-11-29: a left drag as Slate delivers it with the new interface's input pre-processor (PersonalUIPressMove.h): the press along
	 * the path (the frame's preview first), each move to the pre-processor first (which may keep it) and else to the part that took the
	 * press, the release likewise. The pre-processor's capture release is the part's capture lost.
	 */
	void PreprocessedDrag(FHitScene& Scene, FIntPoint From, FIntPoint By)
	{
		PersonalUIPressMove::SetReleaseCaptureForTests([&Scene]
		{
			if (Scene.Handler.IsSet())
			{
				const FWidgetAndPointer H = Scene.Handler.GetValue();
				Scene.Handler.Reset();
				H.Widget->OnMouseCaptureLost(FCaptureLostEvent(0, 0));
			}
		});
		Scene.Press(From);
		// A press nothing under it took is the frame's own move (it has the mouse captured in Slate; the rig sends it no moves).
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		const bool bFrame = !Desk.GetDragging().IsEmpty();
		for (int32 I = 1; I <= 6; ++I)
		{
			const FIntPoint To = From + FIntPoint(By.X * I / 6, By.Y * I / 6);
			if (bFrame)
			{
				Desk.DragTo(To - From, false);
			}
			else if (!PersonalUIPressMove::Move(FVector2D(To) + FVector2D(0.5, 0.5), false))
			{
				Scene.Move(To);
			}
		}
		if (!PersonalUIPressMove::Release())
		{
			Scene.Release(From + By);
		}
		PersonalUIPressMove::SetReleaseCaptureForTests(nullptr);
		Scene.Paint();
	}

	FIntPoint Middle(const FIntRect& R)
	{
		return R.Min + R.Size() / 2;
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

	TSharedRef<SWidget> DeskRoot()
	{
		return SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()];
	}

	// --- Pictures (copies of the Settings tests' helpers) -----------------------------------------------------------------------

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[FMath::Clamp(Y, 0, H - 1) * W + FMath::Clamp(X, 0, W - 1)]; }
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

	struct FRefPart
	{
		FString Cls;
		FString Text;
		FString Label;
		double X = 0, Y = 0, W = 0, H = 0;
		FIntRect Px(int32 Grow = 0) const
		{
			return FIntRect(FMath::FloorToInt(X) - Grow, FMath::FloorToInt(Y) - Grow, FMath::CeilToInt(X + W) + Grow, FMath::CeilToInt(Y + H) + Grow);
		}
	};

	struct FRef
	{
		bool bValid = false;
		double WX = 0, WY = 0, WW = 0, WH = 0;
		TArray<FRefPart> Parts;
		TArray<FRefPart> Find(const FString& ClsStart) const
		{
			return Parts.FilterByPredicate([&ClsStart](const FRefPart& P) { return P.Cls.StartsWith(ClsStart); });
		}
	};

	FRef LoadRef(const TSharedPtr<FJsonObject>& Rects, int32 Step, const TCHAR* Name)
	{
		FRef Out;
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		const TSharedPtr<FJsonObject>* Pic = nullptr;
		if (!Rects || !Rects->TryGetObjectField(FString::FromInt(Step), StepObject) || !(*StepObject)->TryGetObjectField(Name, Pic))
		{
			return Out;
		}
		const TArray<TSharedPtr<FJsonValue>>* W = nullptr;
		if ((*Pic)->TryGetArrayField(TEXT("window"), W) && W->Num() == 4)
		{
			Out.WX = (*W)[0]->AsNumber();
			Out.WY = (*W)[1]->AsNumber();
			Out.WW = (*W)[2]->AsNumber();
			Out.WH = (*W)[3]->AsNumber();
		}
		const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
		if ((*Pic)->TryGetArrayField(TEXT("parts"), Parts))
		{
			for (const TSharedPtr<FJsonValue>& V : *Parts)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				FRefPart P;
				O->TryGetStringField(TEXT("cls"), P.Cls);
				O->TryGetStringField(TEXT("text"), P.Text);
				O->TryGetStringField(TEXT("label"), P.Label);
				const TArray<TSharedPtr<FJsonValue>>* R = nullptr;
				if (O->TryGetArrayField(TEXT("rect"), R) && R->Num() == 4)
				{
					P.X = (*R)[0]->AsNumber();
					P.Y = (*R)[1]->AsNumber();
					P.W = (*R)[2]->AsNumber();
					P.H = (*R)[3]->AsNumber();
				}
				Out.Parts.Add(P);
			}
		}
		Out.bValid = true;
		return Out;
	}

	struct FCompare
	{
		double Mean = 0.0;
		double Share = 0.0;
	};

	FCompare ComparePixels(const FPicture& A, const FPicture& B, const TArray<FIntRect>& Skip)
	{
		double Sum = 0;
		int64 Count = 0, Over = 0;
		for (int32 Y = 0; Y < FMath::Min(A.H, B.H); ++Y)
		{
			for (int32 X = 0; X < FMath::Min(A.W, B.W); ++X)
			{
				if (Skip.ContainsByPredicate([X, Y](const FIntRect& R) { return R.Contains(FIntPoint(X, Y)); }))
				{
					continue;
				}
				const FColor P = A.At(X, Y), Q = B.At(X, Y);
				const int32 DR = FMath::Abs(P.R - Q.R), DG = FMath::Abs(P.G - Q.G), DB = FMath::Abs(P.B - Q.B);
				Sum += (DR + DG + DB) / 3.0;
				++Count;
				Over += FMath::Max3(DR, DG, DB) > 24 ? 1 : 0;
			}
		}
		FCompare C;
		C.Mean = Count ? Sum / Count : 0.0;
		C.Share = Count ? double(Over) / Count : 0.0;
		return C;
	}

	/**
	 * White text's ink in an area, to a fraction of a pixel: each column's (row's) coverage is its whitest pixel's lowest channel over
	 * the area's darkest; the first and last columns with ink count by their coverage (an edge half covered is half a pixel).
	 */
	struct FInk
	{
		bool bAny = false;
		double MidX = 0.0;
		double MidY = 0.0;
	};
	FInk MeasureInk(const FPicture& P, const FIntRect& Area, int32 Level = 150)
	{
		FInk Out;
		const int32 X0 = FMath::Max(0, Area.Min.X), X1 = FMath::Min(P.W, Area.Max.X), Y0 = FMath::Max(0, Area.Min.Y), Y1 = FMath::Min(P.H, Area.Max.Y);
		if (X1 <= X0 || Y1 <= Y0)
		{
			return Out;
		}
		// White and grey only (the text and its edge): a colored pixel (a vial's gloss, a red button's bevel) is not ink.
		auto White = [&P](int32 X, int32 Y)
		{
			const FColor C = P.At(X, Y);
			const int32 Lo = FMath::Min3(C.R, C.G, C.B), Hi = FMath::Max3(C.R, C.G, C.B);
			return Hi - Lo > 40 ? 0 : Lo;
		};
		TArray<double> Cols, Rows;
		Cols.Init(0.0, X1 - X0);
		Rows.Init(0.0, Y1 - Y0);
		int32 Floor = 255;
		int32 Peak = 0;
		for (int32 Y = Y0; Y < Y1; ++Y)
		{
			for (int32 X = X0; X < X1; ++X)
			{
				Floor = FMath::Min(Floor, White(X, Y));
				Peak = FMath::Max(Peak, White(X, Y));
			}
		}
		if (Peak < Level)
		{
			return Out;
		}
		for (int32 Y = Y0; Y < Y1; ++Y)
		{
			for (int32 X = X0; X < X1; ++X)
			{
				const double Cov = FMath::Clamp(double(White(X, Y) - Floor) / double(FMath::Max(1, Peak - Floor)), 0.0, 1.0);
				Cols[X - X0] = FMath::Max(Cols[X - X0], Cov);
				Rows[Y - Y0] = FMath::Max(Rows[Y - Y0], Cov);
			}
		}
		auto Span = [](const TArray<double>& V, int32 Base, double& OutMid)
		{
			const double Min = 0.15;
			int32 First = INDEX_NONE, Last = INDEX_NONE;
			for (int32 I = 0; I < V.Num(); ++I)
			{
				if (V[I] > Min)
				{
					First = First == INDEX_NONE ? I : First;
					Last = I;
				}
			}
			if (First == INDEX_NONE)
			{
				return false;
			}
			const double L = Base + First + 1.0 - V[First], R = Base + Last + V[Last];
			OutMid = (L + R) / 2.0;
			return true;
		};
		Out.bAny = Span(Cols, X0, Out.MidX) && Span(Rows, Y0, Out.MidY);
		return Out;
	}

	/**
	 * A text's ink to a fraction of a pixel, from two pictures of the same piece, with the text and without it: each column's (row's)
	 * coverage is its largest change over the largest in the area; the first and last columns with ink count by their coverage.
	 */
	FInk MeasureTextInk(const FPicture& With, const FPicture& Without, const FIntRect& Area)
	{
		FInk Out;
		const int32 X0 = FMath::Max(0, Area.Min.X), X1 = FMath::Min(With.W, Area.Max.X), Y0 = FMath::Max(0, Area.Min.Y), Y1 = FMath::Min(With.H, Area.Max.Y);
		if (X1 <= X0 || Y1 <= Y0)
		{
			return Out;
		}
		auto Change = [&](int32 X, int32 Y)
		{
			const FColor A = With.At(X, Y), B = Without.At(X, Y);
			return FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B));
		};
		int32 Peak = 0;
		for (int32 Y = Y0; Y < Y1; ++Y) for (int32 X = X0; X < X1; ++X) Peak = FMath::Max(Peak, Change(X, Y));
		if (Peak < 40)
		{
			return Out;
		}
		TArray<double> Cols, Rows;
		Cols.Init(0.0, X1 - X0);
		Rows.Init(0.0, Y1 - Y0);
		for (int32 Y = Y0; Y < Y1; ++Y)
		{
			for (int32 X = X0; X < X1; ++X)
			{
				const double Cov = double(Change(X, Y)) / double(Peak);
				Cols[X - X0] = FMath::Max(Cols[X - X0], Cov);
				Rows[Y - Y0] = FMath::Max(Rows[Y - Y0], Cov);
			}
		}
		auto Span = [](const TArray<double>& V, int32 Base, double& OutMid)
		{
			int32 First = INDEX_NONE, Last = INDEX_NONE;
			for (int32 I = 0; I < V.Num(); ++I)
			{
				if (V[I] > 0.15)
				{
					First = First == INDEX_NONE ? I : First;
					Last = I;
				}
			}
			if (First == INDEX_NONE)
			{
				return false;
			}
			OutMid = (Base + First + 1.0 - V[First] + Base + Last + V[Last]) / 2.0;
			return true;
		};
		Out.bAny = Span(Cols, X0, Out.MidX) && Span(Rows, Y0, Out.MidY);
		return Out;
	}

	/** The box of pixels brighter than a level in every channel (white text) inside an area. Empty when none. */
	FIntRect InkBox(const FPicture& P, const FIntRect& Area, int32 Level = 200)
	{
		FIntRect Box(MAX_int32, MAX_int32, MIN_int32, MIN_int32);
		bool bAny = false;
		for (int32 Y = FMath::Max(0, Area.Min.Y); Y < FMath::Min(P.H, Area.Max.Y); ++Y)
		{
			for (int32 X = FMath::Max(0, Area.Min.X); X < FMath::Min(P.W, Area.Max.X); ++X)
			{
				const FColor C = P.At(X, Y);
				if (C.R > Level && C.G > Level && C.B > Level)
				{
					Box.Min.X = FMath::Min(Box.Min.X, X);
					Box.Min.Y = FMath::Min(Box.Min.Y, Y);
					Box.Max.X = FMath::Max(Box.Max.X, X + 1);
					Box.Max.Y = FMath::Max(Box.Max.Y, Y + 1);
					bAny = true;
				}
			}
		}
		return bAny ? Box : FIntRect();
	}

	TSharedPtr<FJsonObject> LoadRects(const TCHAR* File)
	{
		TSharedPtr<FJsonObject> Rects;
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference") / File)) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			return nullptr;
		}
		return Rects;
	}

	/** The reference's effects list: its names, in its order, with their times (the selected one: Swordsman's Gift). */
	struct FRefSpell
	{
		const TCHAR* Name;
		const TCHAR* Time;
	};
	TArray<FRefSpell> RefSpells()
	{
		// The reference's fourteen in its order; the last is renamed so the client's name order (retail's, case-sensitive) keeps the
		// reference's order (the reference lists Essence Void last), and two more below the view make the list scroll as drawn.
		return {{TEXT("Blessing of the Blade Turner"), TEXT("1:35:23")}, {TEXT("Blessing of the Mace Turner"), TEXT("1:35:28")},
			{TEXT("Boon of the Blade Turner"), TEXT("1:35:33")}, {TEXT("Boon of the Mace Turner"), nullptr}, {TEXT("Caustic Blessing"), TEXT("15:37:58")},
			{TEXT("Caustic Boon"), nullptr}, {TEXT("Executor's Blessing"), TEXT("1:35:13")}, {TEXT("Executor's Boon"), nullptr},
			{TEXT("Gelidite's Gift"), TEXT("1:34:48")}, {TEXT("Icy Blessing"), TEXT("1:34:48")}, {TEXT("Icy Boon"), nullptr},
			{TEXT("Swordsman's Gift"), TEXT("1:35:13")}, {TEXT("Tusker's Gift"), TEXT("1:34:58")}, {TEXT("Void's Essence"), nullptr},
			{TEXT("Yeoman's Gift"), TEXT("1:30:00")}, {TEXT("Zealot's Gift"), TEXT("1:30:00")}};
	}

	int32 Seconds(const TCHAR* Time)
	{
		TArray<FString> Parts;
		FString(Time).ParseIntoArray(Parts, TEXT(":"));
		int32 S = 0;
		for (const FString& P : Parts)
		{
			S = S * 60 + FCString::Atoi(*P);
		}
		return S;
	}

	/** The reference's list as enchantments (one category each, received at Now, the times shown at Now), and their names. */
	void SetRefSpells(double Now, bool bBeneficial = true)
	{
		TArray<FACEActiveEnchantment> All;
		const TArray<FRefSpell> Spells = RefSpells();
		for (int32 I = 0; I < Spells.Num(); ++I)
		{
			All.Add(Ench(1000 + I, 500 + I, 1, bBeneficial, Spells[I].Time ? float(Seconds(Spells[I].Time)) + 0.5f : -1.f, 0.f, Now));
		}
		SetEnchantmentsForTests(All);
		SetSpellTextForTests([Spells](int32 Id, FString& Name, FString& Description)
		{
			const int32 I = Id - 1000;
			if (!Spells.IsValidIndex(I))
			{
				return false;
			}
			Name = Spells[I].Name;
			Description = I == 11 ? TEXT("Increases the Melee Defense skill modifier of a weapon or magic caster by 20%.") : TEXT("A spell.");
			return true;
		});
		SetShowTimesForTests(true);
	}
}

// --- Rules -------------------------------------------------------------------------------------------------------------------------

// Vitals: shares and numbers, both forms, the vial picture's two parts at three lengths, the fill.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudVitalsTest, "ACE.Personal.UI.Hud.Vitals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudVitalsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	const FVital Health{689, 689}, Stamina{607, 843}, Mana{349, 776}, None{0, 0};
	TestEqual(TEXT("numbers with no spaces"), Health.Numbers(), FString(TEXT("689/689")));
	TestEqual(TEXT("stamina numbers"), Stamina.Numbers(), FString(TEXT("607/843")));
	TestEqual(TEXT("the share read as a percentage"), Stamina.Percent(), FString(TEXT("72%")));
	TestEqual(TEXT("mana 45%"), Mana.Percent(), FString(TEXT("45%")));
	TestEqual(TEXT("full 100%"), Health.Percent(), FString(TEXT("100%")));
	TestTrue(TEXT("shares"), FMath::IsNearlyEqual(Stamina.Share(), 607.f / 843.f) && Health.Share() == 1.f && None.Share() == 0.f);
	FACEPlayerVitals Raw;
	Raw.bValid = true;
	Raw.Health = 10; Raw.MaxHealth = 20; Raw.Stamina = 5; Raw.MaxStamina = 50; Raw.Mana = 0; Raw.MaxMana = 40;
	const FVitals V = VitalsFrom(Raw);
	TestTrue(TEXT("from the client's vitals"), V.bValid && V.Health.Numbers() == TEXT("10/20") && V.Stamina.Numbers() == TEXT("5/50") && V.Mana.Numbers() == TEXT("0/40"));
	// HUD sizes (2026-11-29): the inside: the length along (160 to 600, 210 by default), three vials and 1.5 above and below across
	// (13 to 25 high in steps of 2, 17 by default); turned in the vertical form.
	TestEqual(TEXT("the default inside: 210 by 54"), VitalsInsideCss(DefaultLengthCss, DefaultVialCss, false), FVector2D(210.0, 54.0));
	TestEqual(TEXT("vertical: turned"), VitalsInsideCss(DefaultLengthCss, DefaultVialCss, true), FVector2D(54.0, 210.0));
	TestEqual(TEXT("not shorter than 160"), VitalsInsideCss(100.f, 17, false).X, 160.0);
	TestEqual(TEXT("after-merge build 2: longer than 600 (999)"), VitalsInsideCss(999.f, 17, true).Y, 999.0);
	TestEqual(TEXT("not longer than 1200"), VitalsInsideCss(1999.f, 17, true).Y, 1200.0);
	TestEqual(TEXT("not under 13 high"), VitalsInsideCss(210.f, 5, false).Y, 42.0);
	TestEqual(TEXT("not over 25 high"), VitalsInsideCss(210.f, 40, false).Y, 78.0);
	TestEqual(TEXT("seven heights"), NumVialHeights, 7);
	const int32 Heights[7] = {13, 15, 17, 19, 21, 23, 25};
	const float Texts[7] = {10.f, 11.f, 12.f, 13.f, 14.f, 15.f, 16.f};
	const float Windows[7] = {46.f, 52.f, 58.f, 64.f, 70.f, 76.f, 82.f};
	for (int32 I = 0; I < 7; ++I)
	{
		const int32 H = Heights[I];
		const FString At = FString::Printf(TEXT("vials %d: "), H);
		TestEqual(At + TEXT("the text size"), TextCssFor(H), Texts[I]);
		TestEqual(At + TEXT("the window's height (the inside and the 2 px frame)"), ThickCss(H) + 2.f * VitalsFrameCss, Windows[I]);
		TestEqual(At + TEXT("the height read back from the inside"), VialForThickCss(ThickCss(H)), H);
		TestEqual(At + TEXT("its own pictures"), VialPiece(1, H), FName(*FString::Printf(TEXT("vital_stamina_full_%d"), H)));
		for (const int32 Step : PersonalUITestSteps::Steps())
		{
			// The desk snaps the inside across to a height's pixels: a pixel more or less goes back to it; the height is read from its pixels.
			const int32 Px = Css(ThickCss(H), Step);
			TestEqual(At + FString::Printf(TEXT("%d%%: snapped to itself"), Step), SnapThickPx(Px + 1, Step), Px);
			TestEqual(At + FString::Printf(TEXT("%d%%: read from its pixels"), Step), VialForThickPx(Px, Step), H);
		}
	}
	TestEqual(TEXT("an even height goes to the next"), ClampVial(16), 17);
	// A saved size from before (version 1: one height, 13): the length kept, the height the default; version 2 kept as it is.
	{
		FPersonalUIWindowSaved Old;
		Old.bHasSize = true;
		Old.InsideCss = FVector2D(300.0, 42.0);
		TestEqual(TEXT("an old horizontal size: 300 kept, 17 high"), UpgradeVitalsSaved(Old, 1).InsideCss, FVector2D(300.0, 54.0));
		Old.InsideCss = FVector2D(42.0, 250.0);
		TestEqual(TEXT("an old vertical size: 250 kept, 17 high"), UpgradeVitalsSaved(Old, 1).InsideCss, FVector2D(54.0, 250.0));
		Old.InsideCss = FVector2D(300.0, 42.0);
		TestEqual(TEXT("version 2: as saved (13 high)"), UpgradeVitalsSaved(Old, 2).InsideCss, FVector2D(300.0, 42.0));
	}
	// The vial at three lengths at every step, from a 600 picture: the picture's left L - 12 then its last 12, no gap, nothing stretched.
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const int32 Tw = Css(600.f, Step), E = Css(12.f, Step);
		for (const float L : {160.f, 380.f, 600.f})
		{
			const int32 Lp = Css(L, Step);
			const FVialSpans S = VialSpans(Lp, Tw, E);
			const FString At = FString::Printf(TEXT("%d%%, length %.0f: "), Step, L);
			TestEqual(At + TEXT("the two parts make the length"), S.LeftW + S.EndW, Lp);
			TestEqual(At + TEXT("the left part from the picture's left"), S.LeftSrc, 0);
			TestEqual(At + TEXT("the end is the picture's last 12 css px"), S.EndSrc + S.EndW, Tw);
			TestEqual(At + TEXT("the end whole"), S.EndW, E);
		}
		// After-merge build 2: past the picture's length the middle repeats. The parts follow each other with no gap from 0 to the length,
		// each inside the picture (nothing stretched), the end the picture's last 12 css px, and every part after the first continues the
		// period of the one before it (the same column of the pattern), so the middle has no seam.
		const FIntRect Repeat = VialRepeatPx(Tw, Step);
		const int32 Period = Repeat.Min.Y;
		TestTrue(FString::Printf(TEXT("%d%%: the repeated part is a whole number of periods (%d to %d, every %d)"), Step, Repeat.Min.X, Repeat.Max.X, Period),
			Period == Css(30.f, Step) && (Repeat.Max.X - Repeat.Min.X) % Period == 0 && Repeat.Min.X >= Css(33.f, Step) && Repeat.Max.X <= Tw - Css(20.f, Step));
		for (const float L : {601.f, 750.f, 900.f, 1033.f, 1200.f})
		{
			const int32 Lp = Css(L, Step);
			const TArray<FVialPart> Parts = VialParts(Lp, Tw, E, Step);
			const FString At = FString::Printf(TEXT("%d%%, length %.0f: "), Step, L);
			bool bJoined = Parts.Num() >= 3 && Parts[0].Dst == 0, bInside = true, bPeriod = true;
			for (int32 K = 0; K < Parts.Num(); ++K)
			{
				const FVialPart& P = Parts[K];
				bInside &= P.Src >= 0 && P.W > 0 && P.Src + P.W <= Tw;
				if (K > 0)
				{
					bJoined &= P.Dst == Parts[K - 1].Dst + Parts[K - 1].W;
					if (K < Parts.Num() - 1)
					{
						bPeriod &= ((Parts[K - 1].Src + Parts[K - 1].W) - P.Src) % Period == 0;
					}
				}
			}
			TestTrue(At + TEXT("the parts make the length with no gap"), bJoined && Parts.Last().Dst + Parts.Last().W == Lp);
			TestTrue(At + TEXT("every part inside the picture"), bInside);
			TestTrue(At + TEXT("the middle continues the period at every join"), bPeriod);
			TestTrue(At + TEXT("the end is the picture's last 12 css px, whole"), Parts.Last().Src + Parts.Last().W == Tw && Parts.Last().W == E);
		}
		// At 600 and under: the same two parts as before.
		const TArray<FVialPart> At600 = VialParts(Tw, Tw, E, Step);
		TestTrue(FString::Printf(TEXT("%d%%, length 600: the two parts as before"), Step), At600.Num() == 2 && At600[0].W == Tw - E && At600[1].Src == Tw - E);
	}
	TestEqual(TEXT("fill: empty"), FillPx(160, 0.f), 0);
	TestEqual(TEXT("fill: full only at 1"), FillPx(160, 1.f), 160);
	TestEqual(TEXT("fill: nearly full is not full"), FillPx(160, 0.999f), 159);
	TestEqual(TEXT("fill: nearly empty shows"), FillPx(160, 0.001f), 1);
	TestEqual(TEXT("fill: half"), FillPx(160, 0.5f), 80);
	return true;
}

// The vitals window (HUD sizes, 2026-11-29): both forms and the switch (Vertical Vitals Bars); through the frame's input path the length
// dragged past both its limits by the left and right edges, the height through its seven steps and past both ends by the top and bottom
// edges, a corner sizing both; the vertical form with the edges swapped; each height's pictures and text size in the widget; both values
// kept per character and back; the console; an old places file.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudVitalsWindowTest, "ACE.Personal.UI.Hud.VitalsWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudVitalsWindowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudVitalsWindow"));
	const int32 Heights[7] = {13, 15, 17, 19, 21, 23, 25};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1400.f, Step), Css(900.f, Step));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		PersonalUIWindows::CloseAll();
		SetCharacterForTests(FString::Printf(TEXT("test/one%d"), Step));
		SetVertical(false);
		OpenPiecesForTests();
		FHitScene Scene(DeskRoot(), Screen);
		Scene.Paint();
		const int32 F = Css(2.f, Step);
		TestTrue(At + TEXT("the vitals and the status bar are open"), PersonalUIWindows::IsOpen(VitalsId) && PersonalUIWindows::IsOpen(StatusId));
		TestEqual(At + TEXT("horizontal, nothing saved: 214 by 58 (210 long, vials 17)"), D.Rect(VitalsId).Size(), FIntPoint(Css(210.f, Step) + 2 * F, Css(54.f, Step) + 2 * F));
		// Audit fixes 2: the window is the row of buttons' own size at the step (242 by 38 at 100%).
		TestEqual(At + TEXT("the status bar 242 by 38"), D.Rect(StatusId).Size(), SPersonalUIStatusBar::SizePx(Step));
		const TSharedPtr<SPersonalUIVitals> W0 = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
		TestTrue(At + TEXT("the default: vials 17, text 12 px"), W0 && W0->GetBody()->GetBuiltVial() == 17
			&& W0->GetBody()->GetText(0)->GetFont().Size == SPersonalUIVitalsBody::TextFont(17).Size);
		// Quick-show held (the windows' rule); a drag through the frame: its press, the pointer's move as the frame passes it while it has the
		// mouse (the test's scene has no capture), its release.
		D.MoveTo(VitalsId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
		D.Options.bQuickShow = true;
		Scene.Paint();
		auto Drag = [&](FIntPoint From, FIntPoint By, EPersonalUIZone Want, const FString& What)
		{
			const TSharedPtr<SWidget> Took = Scene.Press(From);
			TestTrue(At + What + TEXT(": the press is the frame's"), Took.IsValid() && D.IsDragging() && D.GetDragZone() == Want);
			D.DragTo(By, false);
			Scene.Release(From + By);
			Scene.Paint();
		};
		auto Edge = [&](EPersonalUIZone Z)
		{
			const FIntRect R = D.Rect(VitalsId);
			const int32 In = 1;
			switch (Z)
			{
			case EPersonalUIZone::Left: return FIntPoint(R.Min.X + In, R.Min.Y + R.Height() / 2);
			case EPersonalUIZone::Right: return FIntPoint(R.Max.X - 1 - In, R.Min.Y + R.Height() / 2);
			case EPersonalUIZone::Top: return FIntPoint(R.Min.X + R.Width() / 2, R.Min.Y + In);
			case EPersonalUIZone::Bottom: return FIntPoint(R.Min.X + R.Width() / 2, R.Max.Y - 1 - In);
			case EPersonalUIZone::TopLeft: return FIntPoint(R.Min.X + In, R.Min.Y + In);
			default: return FIntPoint(R.Max.X - 1 - In, R.Max.Y - 1 - In);
			}
		};
		// The length: past the longest by the right edge, past the shortest by the left edge.
		Drag(Edge(EPersonalUIZone::Right), FIntPoint(Css(1100.f, Step), 0), EPersonalUIZone::Right, TEXT("right edge"));
		TestEqual(At + TEXT("dragged past the longest: 1200 (after-merge build 2)"), D.InsidePx(VitalsId).X, Css(1200.f, Step));
		TestTrue(At + TEXT("kept as 1200 css px"), FMath::IsNearlyEqual(VitalsLengthCss(), 1200.f, 1.f));
		Drag(Edge(EPersonalUIZone::Left), FIntPoint(Css(1100.f, Step), 0), EPersonalUIZone::Left, TEXT("left edge"));
		TestEqual(At + TEXT("dragged past the shortest: 160"), D.InsidePx(VitalsId).X, Css(160.f, Step));
		TestEqual(At + TEXT("the length's drags keep the height (17)"), VitalsVialCss(), 17);
		// The height: past the lowest by the bottom edge, then up through the seven heights a step at a time, past the highest.
		Drag(Edge(EPersonalUIZone::Bottom), FIntPoint(0, -Css(200.f, Step)), EPersonalUIZone::Bottom, TEXT("bottom edge"));
		TestEqual(At + TEXT("dragged past the lowest: vials 13 (46 high)"), D.Rect(VitalsId).Height(), Css(42.f, Step) + 2 * F);
		for (int32 I = 0; I < 7; ++I)
		{
			const int32 H = Heights[I];
			if (I > 0)
			{
				// Down by one step's 6 css px (three vials of 2 more), by the bottom edge at even steps, the top edge at odd ones.
				const bool bTop = (I % 2) == 1;
				Drag(Edge(bTop ? EPersonalUIZone::Top : EPersonalUIZone::Bottom), FIntPoint(0, bTop ? -Css(6.f, Step) : Css(6.f, Step)),
					bTop ? EPersonalUIZone::Top : EPersonalUIZone::Bottom, FString::Printf(TEXT("%s edge to %d"), bTop ? TEXT("top") : TEXT("bottom"), H));
			}
			const FString AtH = At + FString::Printf(TEXT("vials %d: "), H);
			TestEqual(AtH + TEXT("the window's height"), D.Rect(VitalsId).Height(), Css(ThickCss(H), Step) + 2 * F);
			TestEqual(AtH + TEXT("the height kept"), VitalsVialCss(), H);
			const TSharedPtr<SPersonalUIVitals> W = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
			const TSharedPtr<SPersonalUIVitalsBody> Body = W ? W->GetBody() : nullptr;
			if (TestTrue(AtH + TEXT("the body"), Body.IsValid()))
			{
				TestEqual(AtH + TEXT("the texts built for it"), Body->GetBuiltVial(), H);
				TestEqual(AtH + FString::Printf(TEXT("its text size (%.0f px)"), TextCssFor(H)), Body->GetText(0)->GetFont().Size, SPersonalUIVitalsBody::TextFont(H).Size);
				const FIntRect Vial = SPersonalUIVitalsBody::VialRectPx(2, D.Rect(VitalsId).Size(), Step);
				TestEqual(AtH + TEXT("each vial as high as its own picture"), Vial.Height(), FPersonalUIStyle::Get().SizePx(VialPiece(2, H)).Y);
				TestFalse(AtH + TEXT("its pictures are there"), FPersonalUIStyle::Get().IsFallback(VialPiece(0, H)) || FPersonalUIStyle::Get().IsFallback(VialPiece(1, H))
					|| FPersonalUIStyle::Get().IsFallback(VialPiece(2, H)));
				TestTrue(AtH + TEXT("the three vials inside the frame"), Vial.Max.Y <= D.Rect(VitalsId).Height() - F);
			}
		}
		Drag(Edge(EPersonalUIZone::Bottom), FIntPoint(0, Css(300.f, Step)), EPersonalUIZone::Bottom, TEXT("bottom edge past the highest"));
		TestEqual(At + TEXT("dragged past the highest: vials 25 (82 high)"), D.Rect(VitalsId).Height(), Css(78.f, Step) + 2 * F);
		// 2026-12-02 (gvbz): no corner sizing; a corner is the short side's, the length only. From 160 by 25 the top left corner out and
		// down, then the bottom right corner out past the longest: the height stays.
		Drag(Edge(EPersonalUIZone::TopLeft), FIntPoint(-Css(100.f, Step), Css(12.f, Step)), EPersonalUIZone::Left, TEXT("top left corner"));
		TestTrue(At + TEXT("the top left corner: 260 long, vials still 25"), FMath::IsNearlyEqual(VitalsLengthCss(), 260.f, 1.f) && VitalsVialCss() == 25);
		// After-merge build 2: back at the left first, so the 1200 css px fit on the 1400 css px screen.
		D.MoveTo(VitalsId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
		Scene.Paint();
		Drag(Edge(EPersonalUIZone::BottomRight), FIntPoint(Css(1100.f, Step), -Css(300.f, Step)), EPersonalUIZone::Right, TEXT("bottom right corner"));
		TestTrue(At + TEXT("the bottom right corner past the longest: 1200, vials still 25"), FMath::IsNearlyEqual(VitalsLengthCss(), 1200.f, 1.f) && VitalsVialCss() == 25);
		// Locked, without Quick-show: no sizing, no moving.
		D.Options = FPersonalUIDeskOptions();
		TestFalse(At + TEXT("locked: the frame does nothing"), D.CanManipulate(VitalsId));
		// 300 by 19, then the vertical form: the same values along the other axis; the edges swap.
		SetVitalsSize(300.f, 19);
		SetVertical(true);
		OpenPiecesForTests();
		Scene.Paint();
		TestEqual(At + TEXT("vertical: 64 by 304"), D.Rect(VitalsId).Size(), FIntPoint(Css(60.f, Step) + 2 * F, Css(300.f, Step) + 2 * F));
		TestTrue(At + TEXT("vertical: the same values"), FMath::IsNearlyEqual(VitalsLengthCss(), 300.f, 1.f) && VitalsVialCss() == 19);
		const TSharedPtr<SPersonalUIVitals> Content = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
		TestTrue(At + TEXT("the window's content is the vertical form"), Content && Content->IsVertical());
		D.Options.bQuickShow = true;
		Scene.Paint();
		D.MoveTo(VitalsId, FIntPoint(Css(100.f, Step), Css(60.f, Step)));
		Scene.Paint();
		Drag(Edge(EPersonalUIZone::Bottom), FIntPoint(0, Css(500.f, Step)), EPersonalUIZone::Bottom, TEXT("vertical: bottom edge"));
		TestTrue(At + TEXT("vertical: the bottom edge is the length (300 to 800)"), FMath::IsNearlyEqual(VitalsLengthCss(), 800.f, 1.f) && VitalsVialCss() == 19);
		Drag(Edge(EPersonalUIZone::Right), FIntPoint(Css(6.f, Step), 0), EPersonalUIZone::Right, TEXT("vertical: right edge"));
		TestTrue(At + TEXT("vertical: the right edge is the height (19 to 21)"), VitalsVialCss() == 21 && D.Rect(VitalsId).Width() == Css(66.f, Step) + 2 * F);
		Drag(Edge(EPersonalUIZone::Left), FIntPoint(Css(100.f, Step), 0), EPersonalUIZone::Left, TEXT("vertical: left edge"));
		TestEqual(At + TEXT("vertical: the left edge past the lowest: 13"), VitalsVialCss(), 13);
		Drag(Edge(EPersonalUIZone::Top), FIntPoint(0, Css(800.f, Step)), EPersonalUIZone::Top, TEXT("vertical: top edge"));
		TestTrue(At + TEXT("vertical: the top edge past the shortest: 160"), FMath::IsNearlyEqual(VitalsLengthCss(), 160.f, 1.f));
		D.Options = FPersonalUIDeskOptions();
		SetVitalsSize(380.f, 23);
		SetVertical(false);
		OpenPiecesForTests();
		Scene.Paint();
		TestTrue(At + TEXT("back to horizontal with the same values"), FMath::IsNearlyEqual(VitalsLengthCss(), 380.f, 1.f) && VitalsVialCss() == 23
			&& D.Rect(VitalsId).Size() == FIntPoint(Css(380.f, Step) + 2 * F, Css(72.f, Step) + 2 * F));
		// Kept per character: another character has its own (the default 210 by 17), the first gets its 380 by 23 back.
		const FIntRect First = D.Rect(VitalsId);
		SetCharacterForTests(FString::Printf(TEXT("test/two%d"), Step));
		OpenPiecesForTests();
		TestEqual(At + TEXT("another character: the default size"), D.InsidePx(VitalsId), FIntPoint(Css(210.f, Step), Css(54.f, Step)));
		SetCharacterForTests(FString::Printf(TEXT("test/one%d"), Step));
		OpenPiecesForTests();
		TestEqual(At + TEXT("the first character's size and place again"), D.Rect(VitalsId), First);
		// The console: personal.UI.Hud vitals <length> <vial height>.
		GEngine->Exec(nullptr, TEXT("personal.UI.Hud vitals 600 25"));
		OpenPiecesForTests();
		TestEqual(At + TEXT("the console: 600 by 25"), D.InsidePx(VitalsId), FIntPoint(Css(600.f, Step), Css(78.f, Step)));
		GEngine->Exec(nullptr, TEXT("personal.UI.Hud vitals 380 23"));
	}
	// The file has both characters, at version 2 with the height.
	FString Text;
	FFileHelper::LoadFileToString(Text, *SavePath());
	// The characters of every step of this run (it can be any one of them).
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		TestTrue(FString::Printf(TEXT("%d%%: the places file keeps both characters"), Step), Text.Contains(FString::Printf(TEXT("test/one%d\""), Step))
			&& Text.Contains(FString::Printf(TEXT("test/two%d\""), Step)) && Text.Contains(VitalsId));
	}
	TestTrue(TEXT("the places file is version 3 (after-merge build 2: the vitals' form)"), Text.Contains(TEXT("\"version\": 3")));
	// A file from before (version 1): the saved length kept, the height the default; a character with nothing saved the default.
	{
		const FString Old = TEXT("{\"version\": 1, \"characters\": {\"test/old\": {\"HudVitals\": {\"w\": 330, \"h\": 42, \"x\": 0.5, \"y\": 0}}}}");
		PersonalUIScale::SetTestStep(100);
		PersonalUIWindows::Desk().SetScreen(FIntPoint(1400, 900), 100);
		ReloadForTests();
		FFileHelper::SaveStringToFile(Old, *SavePath());
		SetVertical(false);
		SetCharacterForTests(TEXT("test/old"));
		OpenPiecesForTests();
		TestTrue(TEXT("version 1: its length (330) kept, the height 17"), FMath::IsNearlyEqual(VitalsLengthCss(), 330.f, 1.f) && VitalsVialCss() == 17);
		SetCharacterForTests(TEXT("test/new"));
		OpenPiecesForTests();
		TestTrue(TEXT("nothing saved: 210 and 17"), FMath::IsNearlyEqual(VitalsLengthCss(), 210.f, 1.f) && VitalsVialCss() == 17);
	}
	PersonalUIScale::SetTestStep(0);
	return true;
}

// After-merge build 2: the vitals' four forms. Each form's window and vial rects at every step (one row: Health, Stamina, Mana from the
// left, each a third; one column: Mana at the top, Health at the bottom), the seven heights, sizing past the limits through the frame,
// moving from anywhere with Quick-show, the click on the vials, one length and height shared by the four forms, the form kept per
// character in UIHud.json, the place kept on screen after a switch and on a screen change, and a file from before this build.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudVitalsFormsTest, "ACE.Personal.UI.Hud.VitalsForms",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudVitalsFormsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudVitalsForms"));
	const EVitalsForm Forms[4] = {EVitalsForm::HorizontalStacked, EVitalsForm::HorizontalRow, EVitalsForm::VerticalStacked, EVitalsForm::VerticalColumn};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1500.f, Step), Css(1400.f, Step));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		PersonalUIWindows::CloseAll();
		SetCharacterForTests(FString::Printf(TEXT("test/forms%d"), Step));
		SetShowNumbersForTests(false);
		OpenPiecesForTests();
		FHitScene Scene(DeskRoot(), Screen);
		Scene.Paint();
		const int32 F = Css(2.f, Step);
		TestEqual(At + TEXT("a new character starts horizontal, stacked"), VitalsForm(), EVitalsForm::HorizontalStacked);
		for (const EVitalsForm Form : Forms)
		{
			const FString AtF = At + FormName(Form) + TEXT(": ");
			const bool bVertical = IsVerticalForm(Form), bStacked = IsStackedForm(Form);
			SetVitalsForm(Form, TEXT("test"));
			SetVitalsSize(DefaultLengthCss, DefaultVialCss);
			OpenPiecesForTests();
			D.MoveTo(VitalsId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
			Scene.Paint();
			const TSharedPtr<SPersonalUIVitals> W = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
			TestTrue(AtF + TEXT("the window's content is the form"), W && W->GetForm() == Form && W->GetBody()->IsRow() == !bStacked);
			const int32 Thick = Css(bStacked ? 54.f : 20.f, Step) + 2 * F, Long = Css(210.f, Step) + 2 * F;
			const FIntRect R = D.Rect(VitalsId);
			TestEqual(AtF + TEXT("the default size (210 long, vials 17)"), R.Size(), bVertical ? FIntPoint(Thick, Long) : FIntPoint(Long, Thick));
			// The vials in the window (the vertical forms are the horizontal drawing turned a quarter left).
			const FIntPoint BodySize = bVertical ? FIntPoint(R.Height(), R.Width()) : R.Size();
			FIntRect In[3];
			for (int32 I = 0; I < 3; ++I)
			{
				const FIntRect V = SPersonalUIVitalsBody::VialRectPx(I, BodySize, Step, !bStacked);
				In[I] = bVertical ? FIntRect(V.Min.Y, R.Height() - V.Max.X, V.Max.Y, R.Height() - V.Min.X) : V;
				TestTrue(AtF + FString::Printf(TEXT("vial %d inside the frame"), I), In[I].Min.X >= F && In[I].Min.Y >= F && In[I].Max.X <= R.Width() - F && In[I].Max.Y <= R.Height() - F);
			}
			if (Form == EVitalsForm::HorizontalStacked)
			{
				TestTrue(AtF + TEXT("Health on top, then Stamina, then Mana, each the whole length"), In[0].Max.Y <= In[1].Min.Y && In[1].Max.Y <= In[2].Min.Y && In[0].Width() == Css(210.f, Step));
			}
			else if (Form == EVitalsForm::HorizontalRow)
			{
				const int32 Len = R.Width() - 2 * F;
				TestTrue(AtF + TEXT("Health at the left, then Stamina, then Mana, end to end"), In[0].Min.X == F && In[0].Max.X == In[1].Min.X && In[1].Max.X == In[2].Min.X && In[2].Max.X == R.Width() - F);
				TestTrue(AtF + TEXT("each bar a third of the length"), FMath::Abs(In[0].Width() * 3 - Len) <= 3 && FMath::Abs(In[1].Width() * 3 - Len) <= 3 && FMath::Abs(In[2].Width() * 3 - Len) <= 3);
				TestTrue(AtF + TEXT("all on one line"), In[0].Min.Y == In[1].Min.Y && In[1].Min.Y == In[2].Min.Y);
			}
			else if (Form == EVitalsForm::VerticalStacked)
			{
				TestTrue(AtF + TEXT("Health at the left, then Stamina, then Mana, each the whole length"), In[0].Max.X <= In[1].Min.X && In[1].Max.X <= In[2].Min.X && In[0].Height() == Css(210.f, Step));
			}
			else
			{
				TestTrue(AtF + TEXT("Mana at the top, then Stamina, Health at the bottom"), In[2].Max.Y == In[1].Min.Y && In[1].Max.Y == In[0].Min.Y && In[2].Min.Y == F && In[0].Max.Y == R.Height() - F);
				TestTrue(AtF + TEXT("all in one column"), In[0].Min.X == In[1].Min.X && In[1].Min.X == In[2].Min.X);
			}
			// The seven heights: the window's thickness, the texts built for each, each vial as high as its own picture.
			for (int32 H = MinVialCss; H <= MaxVialCss; H += 2)
			{
				SetVitalsSize(300.f, H);
				OpenPiecesForTests();
				Scene.Paint();
				const FIntRect RH = D.Rect(VitalsId);
				const int32 Across = bVertical ? RH.Width() : RH.Height();
				TestEqual(AtF + FString::Printf(TEXT("vials %d: the thickness"), H), Across, Css(ThickCss(H, bStacked), Step) + 2 * F);
				TestEqual(AtF + FString::Printf(TEXT("vials %d: kept"), H), VitalsVialCss(), H);
				const TSharedPtr<SPersonalUIVitals> WH = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
				TestTrue(AtF + FString::Printf(TEXT("vials %d: the texts built for it"), H), WH && WH->GetBody()->GetBuiltVial() == H
					&& WH->GetBody()->GetText(0)->GetFont().Size == SPersonalUIVitalsBody::TextFont(H).Size);
			}
			// The click on the vials toggles the numbers (no Quick-show), also at the lowest height.
			SetVitalsSize(300.f, MinVialCss);
			OpenPiecesForTests();
			D.MoveTo(VitalsId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
			D.Options = FPersonalUIDeskOptions();
			Scene.Paint();
			const bool bBefore = ShowNumbers();
			const TSharedPtr<SWidget> Took = Scene.Click(Middle(D.Rect(VitalsId)));
			TestTrue(AtF + TEXT("the click is the vitals'"), Took.IsValid() && Took->GetType() == FName(TEXT("SPersonalUIVitals")));
			TestEqual(AtF + TEXT("a click toggles the numbers"), ShowNumbers(), !bBefore);
			Scene.Click(Middle(D.Rect(VitalsId)));
			// Quick-show held: moving from anywhere on the body, and sizing past both limits by the frame.
			D.Options.bQuickShow = true;
			Scene.Paint();
			// The desk's corners reach 16 css px along each edge, so on a thin form an edge's middle can be its corner: either sizes that edge.
			auto Drag = [&](FIntPoint From, FIntPoint By, EPersonalUIZone Want, const FString& What)
			{
				const TSharedPtr<SWidget> Press = Scene.Press(From);
				const EPersonalUIZone Z = D.GetDragZone();
				const bool bZone = Z == Want || (Want == EPersonalUIZone::Right && (Z == EPersonalUIZone::TopRight || Z == EPersonalUIZone::BottomRight))
					|| (Want == EPersonalUIZone::Bottom && (Z == EPersonalUIZone::BottomLeft || Z == EPersonalUIZone::BottomRight));
				TestTrue(AtF + What + TEXT(": the press is the frame's"), Press.IsValid() && D.IsDragging() && bZone);
				D.DragTo(By, false);
				Scene.Release(From + By);
				Scene.Paint();
			};
			const FIntPoint Before = D.Rect(VitalsId).Min;
			Drag(Middle(D.Rect(VitalsId)), FIntPoint(Css(10.f, Step), Css(10.f, Step)), EPersonalUIZone::Move, TEXT("the body"));
			TestEqual(AtF + TEXT("moved from the body"), D.Rect(VitalsId).Min - Before, FIntPoint(Css(10.f, Step), Css(10.f, Step)));
			// Along the bars: past the shortest (the far edge pulled in), across: past the highest.
			const FIntRect S = D.Rect(VitalsId);
			if (bVertical)
			{
				Drag(FIntPoint(S.Min.X + S.Width() / 2, S.Max.Y - 2), FIntPoint(0, -Css(800.f, Step)), EPersonalUIZone::Bottom, TEXT("the bottom edge"));
				Drag(FIntPoint(S.Max.X - 2, S.Min.Y + Css(80.f, Step)), FIntPoint(Css(300.f, Step), 0), EPersonalUIZone::Right, TEXT("the right edge"));
			}
			else
			{
				Drag(FIntPoint(S.Max.X - 2, S.Min.Y + S.Height() / 2), FIntPoint(-Css(800.f, Step), 0), EPersonalUIZone::Right, TEXT("the right edge"));
				Drag(FIntPoint(S.Min.X + Css(80.f, Step), S.Max.Y - 2), FIntPoint(0, Css(300.f, Step)), EPersonalUIZone::Bottom, TEXT("the bottom edge"));
			}
			TestTrue(AtF + TEXT("sized past the shortest and the highest: 160 by 25"), FMath::IsNearlyEqual(VitalsLengthCss(), MinLengthCss, 1.f) && VitalsVialCss() == MaxVialCss);
			D.Options = FPersonalUIDeskOptions();
		}
		// One length and one height for the four forms.
		SetVitalsForm(EVitalsForm::HorizontalStacked, TEXT("test"));
		OpenPiecesForTests();
		SetVitalsSize(330.f, 19);
		OpenPiecesForTests();
		for (const EVitalsForm Form : {EVitalsForm::HorizontalRow, EVitalsForm::VerticalColumn, EVitalsForm::VerticalStacked, EVitalsForm::HorizontalStacked})
		{
			SetVitalsForm(Form, TEXT("test"));
			TestTrue(At + FormName(Form) + TEXT(": the same length and height after the switch"), FMath::IsNearlyEqual(VitalsLengthCss(), 330.f, 1.f) && VitalsVialCss() == 19);
			const FIntPoint In = D.InsidePx(VitalsId);
			TestEqual(At + FormName(Form) + TEXT(": the length is the window's"), IsVerticalForm(Form) ? In.Y : In.X, Css(330.f, Step));
		}
		// After a switch the vitals stay on screen: long and horizontal at the bottom right, then a vertical form taller than the room below.
		SetVitalsSize(MaxLengthCss, 25);
		OpenPiecesForTests();
		D.MoveTo(VitalsId, Screen - D.Rect(VitalsId).Size());
		for (const EVitalsForm Form : {EVitalsForm::VerticalStacked, EVitalsForm::HorizontalRow, EVitalsForm::VerticalColumn, EVitalsForm::HorizontalStacked})
		{
			SetVitalsForm(Form, TEXT("test"));
			const FIntRect R = D.Rect(VitalsId);
			TestTrue(At + FormName(Form) + FString::Printf(TEXT(": on screen after the switch (%d,%d %dx%d)"), R.Min.X, R.Min.Y, R.Width(), R.Height()),
				R.Min.X >= 0 && R.Min.Y >= 0 && R.Max.X <= Screen.X && R.Max.Y <= Screen.Y);
		}
		// A smaller screen: the place is worked out again, still on screen.
		SetVitalsForm(EVitalsForm::VerticalColumn, TEXT("test"));
		SetVitalsSize(600.f, 17);
		OpenPiecesForTests();
		D.MoveTo(VitalsId, Screen - D.Rect(VitalsId).Size());
		const FIntPoint Small(Css(1000.f, Step), Css(700.f, Step));
		D.SetScreen(Small, Step);
		const FIntRect RS = D.Rect(VitalsId);
		TestTrue(At + TEXT("a smaller screen: still on screen"), RS.Min.X >= 0 && RS.Min.Y >= 0 && RS.Max.X <= Small.X && RS.Max.Y <= Small.Y);
		D.SetScreen(Screen, Step);
		// Kept per character: another has its own form; the first gets its form back.
		SetCharacterForTests(FString::Printf(TEXT("test/formsB%d"), Step));
		OpenPiecesForTests();
		TestEqual(At + TEXT("another character: horizontal, stacked"), VitalsForm(), EVitalsForm::HorizontalStacked);
		SetCharacterForTests(FString::Printf(TEXT("test/forms%d"), Step));
		OpenPiecesForTests();
		TestEqual(At + TEXT("the first character: its form again"), VitalsForm(), EVitalsForm::VerticalColumn);
		TestTrue(At + TEXT("and the window in it"), SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent())->GetForm() == EVitalsForm::VerticalColumn);
	}
	// The file: version 3, the form per character.
	FString Text;
	FFileHelper::LoadFileToString(Text, *SavePath());
	TestTrue(TEXT("the places file is version 3"), Text.Contains(TEXT("\"version\": 3")));
	TestTrue(TEXT("the form kept per character"), Text.Contains(TEXT("\"VitalsForm\": \"vertical column\"")) && Text.Contains(TEXT("\"VitalsForm\": \"horizontal stacked\"")));
	// A file from before this build (version 2, no form): stacked; vertical when the old option is on, read this once. The size kept.
	{
		PersonalUIScale::SetTestStep(100);
		PersonalUIWindows::Desk().SetScreen(FIntPoint(1400, 900), 100);
		const FString Old = TEXT("{\"version\": 2, \"characters\": {\"test/v2a\": {\"HudVitals\": {\"w\": 60, \"h\": 300, \"x\": 0.5, \"y\": 0}},")
			TEXT(" \"test/v2b\": {\"HudVitals\": {\"w\": 330, \"h\": 54, \"x\": 0.5, \"y\": 0}}}}");
		ReloadForTests();
		FFileHelper::SaveStringToFile(Old, *SavePath());
		GConfig->SetBool(TEXT("Personal.UI"), VerticalKey, true, GGameUserSettingsIni);
		SetCharacterForTests(TEXT("test/v2a"));
		OpenPiecesForTests();
		TestEqual(TEXT("before: the old option on gives the vertical, stacked form"), VitalsForm(), EVitalsForm::VerticalStacked);
		TestTrue(TEXT("before: its length (300) and height (19) kept"), FMath::IsNearlyEqual(VitalsLengthCss(), 300.f, 1.f) && VitalsVialCss() == 19);
		GConfig->SetBool(TEXT("Personal.UI"), VerticalKey, false, GGameUserSettingsIni);
		SetCharacterForTests(TEXT("test/v2b"));
		OpenPiecesForTests();
		TestEqual(TEXT("before: the old option off gives the horizontal, stacked form"), VitalsForm(), EVitalsForm::HorizontalStacked);
		TestTrue(TEXT("before: its length (330) and height (17) kept"), FMath::IsNearlyEqual(VitalsLengthCss(), 330.f, 1.f) && VitalsVialCss() == 17);
		// After that the saved form holds: the option is no longer read (a new load with it off keeps the first character vertical).
		ReloadForTests();
		SetCharacterForTests(TEXT("test/v2a"));
		OpenPiecesForTests();
		TestEqual(TEXT("then the saved form holds"), VitalsForm(), EVitalsForm::VerticalStacked);
		// The console verb sets the saved form (the orientation, keeping stacked or not); the old option is not written.
		GEngine->Exec(nullptr, TEXT("personal.UI.Hud vertical 0"));
		TestEqual(TEXT("the console: horizontal, still stacked"), VitalsForm(), EVitalsForm::HorizontalStacked);
		bool bOn = true;
		GConfig->GetBool(TEXT("Personal.UI"), VerticalKey, bOn, GGameUserSettingsIni);
		GEngine->Exec(nullptr, TEXT("personal.UI.Hud vertical 1"));
		bool bAfter = false;
		GConfig->GetBool(TEXT("Personal.UI"), VerticalKey, bAfter, GGameUserSettingsIni);
		TestTrue(TEXT("the console: vertical, stacked, the old option not written"), VitalsForm() == EVitalsForm::VerticalStacked && !bOn && !bAfter);
	}
	PersonalUIScale::SetTestStep(0);
	return true;
}

// After-merge build 2: the vitals' two buttons in each form at every step. Hidden without Quick-show (a click there is the vitals' own);
// shown while it is held, in their places (inside the frame, 2 css px apart; horizontal at the bottom left, vertical stacked at the bottom
// right, one column one above the other with Change Orientation on top); their pieces and tooltips; a press never moves or sizes the
// vitals, also over the resize corner; each acts on release over it (and not off it): Change Orientation keeps stacked or not, the
// second button splits or stacks.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudVitalsButtonsTest, "ACE.Personal.UI.Hud.VitalsButtons",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudVitalsButtonsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudVitalsButtons"));
	const EVitalsForm Forms[4] = {EVitalsForm::HorizontalStacked, EVitalsForm::HorizontalRow, EVitalsForm::VerticalStacked, EVitalsForm::VerticalColumn};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1400.f, Step), Css(900.f, Step));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		PersonalUIWindows::CloseAll();
		SetCharacterForTests(FString::Printf(TEXT("test/buttons%d"), Step));
		SetShowNumbersForTests(false);
		OpenPiecesForTests();
		FHitScene Scene(DeskRoot(), Screen);
		const int32 B = Css(18.f, Step), G = Css(2.f, Step);
		TestEqual(At + TEXT("the buttons' pieces are 18 css px"), FPersonalUIStyle::Get().SizePx(TEXT("vitals_orient")), FIntPoint(B, B));
		for (const TCHAR* Piece : {TEXT("vitals_orient"), TEXT("vitals_orient_hover"), TEXT("vitals_orient_held"), TEXT("vitals_split"), TEXT("vitals_split_hover"),
			TEXT("vitals_split_held"), TEXT("vitals_stack"), TEXT("vitals_stack_hover"), TEXT("vitals_stack_held")})
		{
			TestFalse(At + Piece + TEXT(" is there"), FPersonalUIStyle::Get().IsFallback(Piece));
		}
		for (const EVitalsForm Form : Forms)
		{
			for (const int32 Vial : {DefaultVialCss, MinVialCss})
			{
				const FString AtF = At + FormName(Form) + FString::Printf(TEXT(", vials %d: "), Vial);
				D.Options = FPersonalUIDeskOptions();
				SetVitalsForm(Form, TEXT("test"));
				SetVitalsSize(DefaultLengthCss, Vial);
				OpenPiecesForTests();
				D.MoveTo(VitalsId, FIntPoint(Css(300.f, Step), Css(200.f, Step)));
				Scene.Paint();
				TSharedPtr<SPersonalUIVitals> W = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
				if (!TestTrue(AtF + TEXT("the vitals"), W.IsValid() && W->GetButton(0).IsValid() && W->GetButton(1).IsValid()))
				{
					continue;
				}
				const FIntRect R = D.Rect(VitalsId);
				// Hidden without Quick-show: a click on their place is the vitals' own.
				TestFalse(AtF + TEXT("hidden without Quick-show"), W->ButtonsShown());
				const FIntRect B0 = SPersonalUIVitals::ButtonRectPx(0, Form, R.Size(), Step), B1 = SPersonalUIVitals::ButtonRectPx(1, Form, R.Size(), Step);
				const bool bNumbers = ShowNumbers();
				const TSharedPtr<SWidget> Took = Scene.Click(Middle(FIntRect(R.Min + B0.Min, R.Min + B0.Max)));
				TestTrue(AtF + TEXT("hidden: a click there is the vitals' click"), Took.IsValid() && Took->GetType() == FName(TEXT("SPersonalUIVitals")) && ShowNumbers() != bNumbers);
				TestEqual(AtF + TEXT("hidden: the form stays"), VitalsForm(), Form);
				Scene.Click(Middle(FIntRect(R.Min + B0.Min, R.Min + B0.Max)));
				// Quick-show held: shown, in their places.
				D.Options.bQuickShow = true;
				Scene.Paint();
				TestTrue(AtF + TEXT("shown with Quick-show"), W->ButtonsShown());
				const FIntRect Drawn0 = RectOf(W->GetButton(0)), Drawn1 = RectOf(W->GetButton(1));
				TestEqual(AtF + TEXT("Change Orientation as placed"), Drawn0, FIntRect(R.Min + B0.Min, R.Min + B0.Max));
				TestEqual(AtF + TEXT("the second button as placed"), Drawn1, FIntRect(R.Min + B1.Min, R.Min + B1.Max));
				const int32 L = FMath::Max(1, Css(1.f, Step));
				// Inside the thin line where the window holds the button and both lines; where it is thinner (one row or one column at the
				// lowest height, 120% and 160%: a pixel short), the button lies against the window's edge, inside the window.
				const FIntRect Both(FMath::Min(B0.Min.X, B1.Min.X), FMath::Min(B0.Min.Y, B1.Min.Y), FMath::Max(B0.Max.X, B1.Max.X), FMath::Max(B0.Max.Y, B1.Max.Y));
				const bool bFitsX = R.Width() >= Both.Width() + 2 * L, bFitsY = R.Height() >= Both.Height() + 2 * L;
				TestTrue(AtF + TEXT("both 18 css px, inside the thin line (or against the edge where it does not fit)"), B0.Size() == FIntPoint(B, B) && B1.Size() == FIntPoint(B, B)
					&& Both.Min.X >= (bFitsX ? L : 0) && Both.Min.Y >= (bFitsY ? L : 0) && Both.Max.X <= R.Width() - (bFitsX ? L : 0) && Both.Max.Y <= R.Height() - (bFitsY ? L : 0));
				const int32 In = Css(2.f, Step);
				if (Form == EVitalsForm::VerticalColumn)
				{
					TestTrue(AtF + TEXT("one above the other at the bottom, Change Orientation on top, 2 apart"), B0.Min.X == B1.Min.X && B1.Min.Y == B0.Max.Y + G && B1.Max.Y == R.Height() - In);
					TestTrue(AtF + TEXT("at the right, 2 in where the column is wide enough"), Vial == DefaultVialCss ? B0.Max.X == R.Width() - In : B0.Max.X <= R.Width());
				}
				else
				{
					TestTrue(AtF + TEXT("side by side, 2 apart, Change Orientation first"), B0.Min.Y == B1.Min.Y && B1.Min.X == B0.Max.X + G);
					const bool bThin = !IsStackedForm(Form) && Vial == MinVialCss;
					TestTrue(AtF + TEXT("at the bottom, 2 in where it is high enough"), bThin ? B0.Max.Y <= R.Height() : B0.Max.Y == R.Height() - In);
					if (IsVerticalForm(Form))
					{
						TestEqual(AtF + TEXT("at the right, 2 in"), B1.Max.X, R.Width() - In);
					}
					else
					{
						TestEqual(AtF + TEXT("at the left, 2 in"), B0.Min.X, In);
					}
				}
				// Pieces and tooltips.
				const bool bStacked = IsStackedForm(Form);
				TestEqual(AtF + TEXT("the first is vitals_orient"), W->GetButton(0)->GetPiece(), FName(TEXT("vitals_orient")));
				TestEqual(AtF + TEXT("the second's piece"), W->GetButton(1)->GetPiece(), FName(bStacked ? TEXT("vitals_split") : TEXT("vitals_stack")));
				W->ShowTipFor(0, FVector2D(R.Min + B0.Min));
				TestEqual(AtF + TEXT("tooltip: Change Orientation"), W->GetOpenTip(), FString(TEXT("Change Orientation")));
				W->ShowTipFor(1, FVector2D(R.Min + B1.Min));
				TestEqual(AtF + TEXT("tooltip of the second"), W->GetOpenTip(), FString(bStacked ? TEXT("Split") : TEXT("Stack")));
				W->CloseTip();
				// Hover and held looks; a press over the resize corner (the button's bottom outer pixels) does not move or size anything.
				const FIntPoint CornerPoint = Form == EVitalsForm::VerticalColumn || IsVerticalForm(Form) ? R.Min + FIntPoint(B1.Max.X - 2, B1.Max.Y - 2)
					: R.Min + FIntPoint(B0.Min.X + 1, B0.Max.Y - 2);
				const int32 Which = IsVerticalForm(Form) ? 1 : 0;
				const EPersonalUIZone Zone = D.ZoneAt(VitalsId, CornerPoint - R.Min);
				TestTrue(AtF + TEXT("the press point is in the frame's resize corner"), Zone == EPersonalUIZone::BottomLeft || Zone == EPersonalUIZone::BottomRight || Zone == EPersonalUIZone::Bottom
					|| Zone == EPersonalUIZone::Left || Zone == EPersonalUIZone::Right);
				Scene.Hover(CornerPoint);
				TestTrue(AtF + TEXT("hover look"), W->GetButton(Which)->GetLook() == EPersonalUIPressLook::Hover && W->GetButton(Which)->GetPiece().ToString().EndsWith(TEXT("_hover")));
				const TSharedPtr<SWidget> Pressed = Scene.Press(CornerPoint);
				TestTrue(AtF + TEXT("the press is the button's"), Pressed == StaticCastSharedPtr<SWidget>(W->GetButton(Which)));
				TestFalse(AtF + TEXT("the press starts no move or size"), D.IsDragging());
				TestTrue(AtF + TEXT("held look"), W->GetButton(Which)->GetLook() == EPersonalUIPressLook::Held && W->GetButton(Which)->GetPiece().ToString().EndsWith(TEXT("_held")));
				// Released off it: nothing.
				Scene.Release(R.Min - FIntPoint(Css(40.f, Step), Css(40.f, Step)));
				TestEqual(AtF + TEXT("released off the button: the form stays"), VitalsForm(), Form);
				TestEqual(AtF + TEXT("released off the button: the window stays"), D.Rect(VitalsId), R);
				// Released on it: the switch.
				const EVitalsForm Want = Which == 0 ? FormOf(!IsVerticalForm(Form), bStacked) : FormOf(IsVerticalForm(Form), !bStacked);
				Scene.Press(CornerPoint);
				TestFalse(AtF + TEXT("again: no move or size"), D.IsDragging());
				TestEqual(AtF + TEXT("no switch before the release"), VitalsForm(), Form);
				Scene.Release(CornerPoint);
				TestEqual(AtF + (Which == 0 ? TEXT("Change Orientation: the other orientation, stacked or not kept") : bStacked ? TEXT("Split: one row or one column") : TEXT("Stack: stacked")),
					VitalsForm(), Want);
				TestTrue(AtF + TEXT("the same length and height after it"), FMath::IsNearlyEqual(VitalsLengthCss(), DefaultLengthCss, 1.f) && VitalsVialCss() == Vial);
				W = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
				TestTrue(AtF + TEXT("the window in the new form"), W && W->GetForm() == Want);
				// The other button by its middle.
				Scene.Paint();
				const FIntRect R2 = D.Rect(VitalsId);
				const int32 Other = 1 - Which;
				const FIntRect BO = SPersonalUIVitals::ButtonRectPx(Other, Want, R2.Size(), Step);
				Scene.Click(Middle(FIntRect(R2.Min + BO.Min, R2.Min + BO.Max)));
				const EVitalsForm Want2 = Other == 0 ? FormOf(!IsVerticalForm(Want), IsStackedForm(Want)) : FormOf(IsVerticalForm(Want), !IsStackedForm(Want));
				TestEqual(AtF + TEXT("the other button by its middle"), VitalsForm(), Want2);
				D.Options = FPersonalUIDeskOptions();
			}
		}
	}
	PersonalUIScale::SetTestStep(0);
	return true;
}

// 2026-12-02 (the buttons' jiggle): while the vitals are sized from the top edge, moved, or switched to another form, the two buttons sit at
// their fixed inset from the window's rect in every frame (one prepass and paint after each step), in all four forms at every step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudVitalsButtonsFollowTest, "ACE.Personal.UI.Hud.VitalsButtonsFollow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudVitalsButtonsFollowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudVitalsButtonsFollow"));
	const EVitalsForm Forms[4] = {EVitalsForm::HorizontalStacked, EVitalsForm::HorizontalRow, EVitalsForm::VerticalStacked, EVitalsForm::VerticalColumn};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1400.f, Step), Css(900.f, Step));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		PersonalUIWindows::CloseAll();
		SetCharacterForTests(FString::Printf(TEXT("test/follow%d"), Step));
		SetShowNumbersForTests(false);
		OpenPiecesForTests();
		FHitScene Scene(DeskRoot(), Screen);
		for (int32 FormIndex = 0; FormIndex < 4; ++FormIndex)
		{
			const EVitalsForm Form = Forms[FormIndex];
			const FString AtF = At + FormName(Form) + TEXT(": ");
			D.Options = FPersonalUIDeskOptions();
			SetVitalsForm(Form, TEXT("test"));
			SetVitalsSize(DefaultLengthCss, DefaultVialCss);
			OpenPiecesForTests();
			D.MoveTo(VitalsId, FIntPoint(Css(300.f, Step), Css(300.f, Step)));
			D.Options.bQuickShow = true;
			Scene.Paint();
			// The buttons' drawn rects against the window's rect of this frame.
			auto Check = [&](const FString& What)
			{
				const TSharedPtr<SPersonalUIVitals> W = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
				if (!TestTrue(AtF + What + TEXT(": the vitals and their buttons"), W.IsValid() && W->GetButton(0).IsValid() && W->GetButton(1).IsValid()))
				{
					return;
				}
				const FIntRect R = D.Rect(VitalsId);
				for (int32 I = 0; I < 2; ++I)
				{
					const FIntRect B = SPersonalUIVitals::ButtonRectPx(I, W->GetForm(), R.Size(), Step);
					TestEqual(AtF + What + FString::Printf(TEXT(": button %d at its inset from the window"), I), RectOf(W->GetButton(I)), FIntRect(R.Min + B.Min, R.Min + B.Max));
				}
			};
			Check(TEXT("at rest"));
			// Sizing from the top edge, in steps that grow and shrink it: the bottom stays, the buttons with it.
			const FIntRect Start = D.Rect(VitalsId);
			const FIntPoint TopAt(Start.Min.X + Start.Width() / 2, Start.Min.Y + 1);
			Scene.Press(TopAt);
			const EPersonalUIZone Z = D.GetDragZone();
			TestTrue(AtF + TEXT("the press sizes the top edge"), D.IsDragging() && (Z == EPersonalUIZone::Top || Z == EPersonalUIZone::TopLeft || Z == EPersonalUIZone::TopRight));
			int32 Changed = 0;
			FIntRect Before = Start;
			for (const float By : {-5.f, -17.f, -30.f, -12.f, 4.f, -48.f, -61.f, -20.f, -3.f, 6.f})
			{
				D.DragTo(FIntPoint(0, Css(By, Step)), false);
				Scene.PaintOnce();
				const FIntRect R = D.Rect(VitalsId);
				Changed += R.Size() != Before.Size() ? 1 : 0;
				Before = R;
				TestEqual(AtF + FString::Printf(TEXT("top edge at %.0f css px: the bottom stays"), By), R.Max.Y, Start.Max.Y);
				Check(FString::Printf(TEXT("top edge at %.0f css px"), By));
			}
			Scene.Release(TopAt + FIntPoint(0, Css(-3.f, Step)));
			TestTrue(AtF + TEXT("the drag changed the size in several frames"), Changed >= 3);
			// A move from the body, in steps.
			Scene.Paint();
			const FIntRect Placed = D.Rect(VitalsId);
			const FIntPoint MoveAt = Middle(Placed);
			Scene.Press(MoveAt);
			TestTrue(AtF + TEXT("the press moves the window"), D.IsDragging() && D.GetDragZone() == EPersonalUIZone::Move);
			for (const FIntPoint By : {FIntPoint(7, 3), FIntPoint(-25, 40), FIntPoint(60, -12)})
			{
				D.DragTo(FIntPoint(Css(float(By.X), Step), Css(float(By.Y), Step)), false);
				Scene.PaintOnce();
				Check(FString::Printf(TEXT("moved by %d,%d"), By.X, By.Y));
			}
			Scene.Release(MoveAt);
			// A change of form: the new window's first frame.
			Scene.Paint();
			SetVitalsForm(Forms[(FormIndex + 1) % 4], TEXT("test"));
			Scene.PaintOnce();
			Check(TEXT("first frame after a change of form"));
			D.Options = FPersonalUIDeskOptions();
		}
	}
	PersonalUIScale::SetTestStep(0);
	return true;
}

// 2026-12-02 (gvbz): the vitals size in length or in height, never both. In the four forms, at the lowest and the highest height, at
// the lengths 300 and (after-merge build 3) 160, the shortest, at every step: each corner (its outer pixel, 1 px in, 4 css px in) is the short side's edge, the middle of each side its own edge, 10 css px
// from a long side's end still the long side; every one a one-axis zone and cursor. A drag from each corner, diagonally, changes only the
// length. The desk's corners stay for every other window (a window spec without the flag still has them).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudVitalsNoCornersTest, "ACE.Personal.UI.Hud.VitalsNoCorners",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudVitalsNoCornersTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudVitalsNoCorners"));
	const EVitalsForm Forms[4] = {EVitalsForm::HorizontalStacked, EVitalsForm::HorizontalRow, EVitalsForm::VerticalStacked, EVitalsForm::VerticalColumn};
	const float By = 30.f;
	auto OneAxis = [](EPersonalUIZone Z) { return Z == EPersonalUIZone::Left || Z == EPersonalUIZone::Right || Z == EPersonalUIZone::Top || Z == EPersonalUIZone::Bottom; };
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1400.f, Step), Css(900.f, Step));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		PersonalUIWindows::CloseAll();
		SetCharacterForTests(FString::Printf(TEXT("test/corners%d"), Step));
		SetShowNumbersForTests(false);
		OpenPiecesForTests();
		FHitScene Scene(DeskRoot(), Screen);
		const FPersonalUIWindowSpec* Spec = D.FindSpec(VitalsId);
		TestTrue(At + TEXT("the vitals have no corners"), Spec && Spec->bNoCorners);
		for (const FString& Id : D.Order())
		{
			const FPersonalUIWindowSpec* Other = D.FindSpec(Id);
			TestTrue(At + Id + TEXT(": every other window keeps its corners"), Id == VitalsId || (Other && !Other->bNoCorners));
		}
		for (const EVitalsForm Form : Forms)
		{
			const bool bVertical = IsVerticalForm(Form);
			// The short sides size the length: left and right when horizontal, top and bottom when vertical.
			const EPersonalUIZone ShortA = bVertical ? EPersonalUIZone::Top : EPersonalUIZone::Left, ShortB = bVertical ? EPersonalUIZone::Bottom : EPersonalUIZone::Right;
			const EPersonalUIZone LongA = bVertical ? EPersonalUIZone::Left : EPersonalUIZone::Top, LongB = bVertical ? EPersonalUIZone::Right : EPersonalUIZone::Bottom;
			for (const int32 Case : {0, 1, 2, 3})
			{
				const int32 Vial = Case % 2 == 0 ? MinVialCss : MaxVialCss;
				const float BaseLength = Case < 2 ? 300.f : MinLengthCss;
				const FString AtF = At + FormName(Form) + FString::Printf(TEXT(", length %.0f, vials %d: "), BaseLength, Vial);
				auto Place = [&]()
				{
					D.Options = FPersonalUIDeskOptions();
					SetVitalsForm(Form, TEXT("test"));
					SetVitalsSize(BaseLength, Vial);
					OpenPiecesForTests();
					D.MoveTo(VitalsId, FIntPoint(Css(300.f, Step), Css(200.f, Step)));
					D.Options.bQuickShow = true;
					Scene.Paint();
				};
				Place();
				const FIntRect R = D.Rect(VitalsId);
				auto Expect = [&](FIntPoint Local, EPersonalUIZone Want, const FString& What)
				{
					const EPersonalUIZone Z = D.ZoneAt(VitalsId, Local);
					const EMouseCursor::Type Cursor = PersonalUIWindows::CursorAt(R.Min + Local);
					TestTrue(AtF + What + FString::Printf(TEXT(" (%d,%d): one axis, the expected edge"), Local.X, Local.Y), OneAxis(Z) && Z == Want);
					TestTrue(AtF + What + TEXT(": a one-axis cursor"), Cursor == SPersonalUIFrameWindow::CursorFor(Want)
						&& (Cursor == EMouseCursor::ResizeLeftRight || Cursor == EMouseCursor::ResizeUpDown));
				};
				const int32 W = R.Width(), H = R.Height();
				// The corners: each is the short side's.
				for (const int32 In : {0, 1, Css(4.f, Step)})
				{
					Expect(FIntPoint(In, In), ShortA, TEXT("top left corner"));
					Expect(FIntPoint(W - 1 - In, In), bVertical ? ShortA : ShortB, TEXT("top right corner"));
					Expect(FIntPoint(In, H - 1 - In), bVertical ? ShortB : ShortA, TEXT("bottom left corner"));
					Expect(FIntPoint(W - 1 - In, H - 1 - In), ShortB, TEXT("bottom right corner"));
				}
				// The middle of each side.
				Expect(FIntPoint(1, H / 2), EPersonalUIZone::Left, TEXT("middle of the left side"));
				Expect(FIntPoint(W - 2, H / 2), EPersonalUIZone::Right, TEXT("middle of the right side"));
				Expect(FIntPoint(W / 2, 1), EPersonalUIZone::Top, TEXT("middle of the top side"));
				Expect(FIntPoint(W / 2, H - 2), EPersonalUIZone::Bottom, TEXT("middle of the bottom side"));
				// A long side near its ends (where the desk's corners reached before): still the long side, the height.
				const int32 Near = Css(10.f, Step);
				Expect(bVertical ? FIntPoint(1, Near) : FIntPoint(Near, 1), LongA, TEXT("a long side 10 css px from its start"));
				Expect(bVertical ? FIntPoint(W - 2, H - 1 - Near) : FIntPoint(W - 1 - Near, H - 2), LongB, TEXT("the other long side 10 css px from its end"));
				// A drag from each corner, diagonally: out along the length, and across toward a change of height (out at the lowest, in at the
				// highest). Only the length changes. From the corner's outer pixel, which no button reaches in any form.
				const int32 Across = Vial == MinVialCss ? 1 : -1;
				const struct { FIntPoint Corner; FIntPoint Out; const TCHAR* Name; } Corners[4] = {
					{FIntPoint(0, 0), FIntPoint(-1, -1), TEXT("top left")},
					{FIntPoint(W - 1, 0), FIntPoint(1, -1), TEXT("top right")},
					{FIntPoint(0, H - 1), FIntPoint(-1, 1), TEXT("bottom left")},
					{FIntPoint(W - 1, H - 1), FIntPoint(1, 1), TEXT("bottom right")}};
				for (const auto& C : Corners)
				{
					Place();
					const FIntRect Start = D.Rect(VitalsId);
					const FIntPoint From = Start.Min + C.Corner;
					const FIntPoint Pull = bVertical ? FIntPoint(C.Out.X * Across * Css(By, Step), C.Out.Y * Css(By, Step))
						: FIntPoint(C.Out.X * Css(By, Step), C.Out.Y * Across * Css(By, Step));
					const TSharedPtr<SWidget> Took = Scene.Press(From);
					const EPersonalUIZone Z = D.GetDragZone();
					TestTrue(AtF + C.Name + TEXT(" corner: the press sizes a short side"), Took.IsValid() && D.IsDragging() && (Z == ShortA || Z == ShortB));
					D.DragTo(Pull, true);
					Scene.Release(From + Pull);
					Scene.Paint();
					const FIntRect End = D.Rect(VitalsId);
					TestTrue(AtF + C.Name + FString::Printf(TEXT(" corner: the length out by %.0f (%.1f)"), By, VitalsLengthCss()), FMath::IsNearlyEqual(VitalsLengthCss(), BaseLength + By, 1.f));
					TestEqual(AtF + C.Name + TEXT(" corner: the height kept"), VitalsVialCss(), Vial);
					TestEqual(AtF + C.Name + TEXT(" corner: the thickness kept"), bVertical ? End.Width() : End.Height(), bVertical ? Start.Width() : Start.Height());
				}
				D.Options = FPersonalUIDeskOptions();
			}
		}
	}
	PersonalUIScale::SetTestStep(0);
	// The shared code: a window without the flag keeps its corners; with it, the same point is the short side's.
	{
		FPersonalUIDesk Plain;
		Plain.SetScreen(FIntPoint(1400, 900), 100);
		Plain.Options.bQuickShow = true;
		FPersonalUIWindowSpec Spec;
		Spec.Id = TEXT("TestNoCorners");
		Spec.Resize = EPersonalUIResize::All;
		Spec.DefaultInsideCss = FVector2D(200.0, 20.0);
		Plain.Open(Spec);
		TestEqual(TEXT("the desk's default: a corner sizes both"), Plain.ZoneAt(Spec.Id, FIntPoint(0, 0)), EPersonalUIZone::TopLeft);
		Spec.bNoCorners = true;
		Plain.Open(Spec);
		TestEqual(TEXT("corners off: the short side's edge"), Plain.ZoneAt(Spec.Id, FIntPoint(0, 0)), EPersonalUIZone::Left);
	}
	return true;
}

// After-merge build 3: the vitals' number texts follow a change of length in the same frame. While the length is dragged by the left or
// the right edge (one prepass and paint after each step), each vial's text box lies on the vial worked out from this frame's size, and
// its text keeps its ink-centered place in it, in both horizontal forms at every step. Before, both read the cached size of the frame before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudVitalsNumbersFollowTest, "ACE.Personal.UI.Hud.VitalsNumbersFollow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudVitalsNumbersFollowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudVitalsNumbersFollow"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1600.f, Step), Css(900.f, Step));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		PersonalUIWindows::CloseAll();
		SetCharacterForTests(FString::Printf(TEXT("test/numbers%d"), Step));
		SetShowNumbersForTests(true);
		OpenPiecesForTests();
		FHitScene Scene(DeskRoot(), Screen);
		for (const EVitalsForm Form : {EVitalsForm::HorizontalStacked, EVitalsForm::HorizontalRow})
		{
			const FString AtF = At + FormName(Form) + TEXT(": ");
			D.Options = FPersonalUIDeskOptions();
			SetVitalsForm(Form, TEXT("test"));
			SetVitalsSize(300.f, DefaultVialCss);
			OpenPiecesForTests();
			D.MoveTo(VitalsId, FIntPoint(Css(500.f, Step), Css(300.f, Step)));
			D.Options.bQuickShow = true;
			Scene.Paint();
			Scene.Paint();
			const bool bRow = !IsStackedForm(Form);
			// At rest: each text's left from its box's middle (its ink-centered place, the text not changing while the length does).
			int32 Rest[3] = {0, 0, 0};
			auto Body = [&]() { const TSharedPtr<SPersonalUIVitals> W = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent()); return W ? W->GetBody() : nullptr; };
			if (!TestTrue(AtF + TEXT("the vitals' body"), Body().IsValid()))
			{
				continue;
			}
			for (int32 I = 0; I < 3; ++I)
			{
				const FIntRect Box = RectOf(Body()->GetTextBox(I)), Txt = RectOf(Body()->GetText(I));
				Rest[I] = Txt.Min.X - (Box.Min.X + Box.Max.X) / 2;
			}
			auto Check = [&](const FString& What)
			{
				const TSharedPtr<SPersonalUIVitalsBody> B = Body();
				const FIntRect BR = RectOf(B);
				for (int32 I = 0; I < 3; ++I)
				{
					const FIntRect V = SPersonalUIVitalsBody::VialRectPx(I, BR.Size(), Step, bRow);
					const FIntRect Box = RectOf(B->GetTextBox(I)), Txt = RectOf(B->GetText(I));
					TestTrue(AtF + What + FString::Printf(TEXT(": vial %d's text box on its vial (box %d..%d, vial %d..%d)"), I, Box.Min.X, Box.Max.X, BR.Min.X + V.Min.X, BR.Min.X + V.Max.X),
						FMath::Abs(Box.Min.X - (BR.Min.X + V.Min.X)) <= 1 && FMath::Abs(Box.Max.X - (BR.Min.X + V.Max.X)) <= 1);
					const int32 Off = Txt.Min.X - (Box.Min.X + Box.Max.X) / 2;
					TestTrue(AtF + What + FString::Printf(TEXT(": vial %d's text centered in it (%d from the middle, at rest %d)"), I, Off, Rest[I]), FMath::Abs(Off - Rest[I]) <= 1);
				}
			};
			for (const bool bLeft : {true, false})
			{
				Scene.Paint();
				const FIntRect Start = D.Rect(VitalsId);
				const FIntPoint EdgeAt(bLeft ? Start.Min.X + 1 : Start.Max.X - 2, Start.Min.Y + Start.Height() / 2);
				Scene.Press(EdgeAt);
				const EPersonalUIZone Z = D.GetDragZone();
				if (!TestTrue(AtF + FString::Printf(TEXT("the press sizes the %s edge"), bLeft ? TEXT("left") : TEXT("right")), D.IsDragging() && (bLeft ? Z == EPersonalUIZone::Left : Z == EPersonalUIZone::Right)))
				{
					Scene.Release(EdgeAt);
					continue;
				}
				int32 Changed = 0;
				FIntRect Before = Start;
				for (const float By : {-5.f, -17.f, -30.f, -12.f, 4.f, -48.f, 20.f, 61.f, -3.f, 6.f})
				{
					D.DragTo(FIntPoint(Css(bLeft ? By : -By, Step), 0), false);
					Scene.PaintOnce();
					const FIntRect R = D.Rect(VitalsId);
					Changed += R.Width() != Before.Width() ? 1 : 0;
					Before = R;
					Check(FString::Printf(TEXT("%s edge at %.0f css px"), bLeft ? TEXT("left") : TEXT("right"), bLeft ? By : -By));
				}
				Scene.Release(EdgeAt);
				TestTrue(AtF + TEXT("the drag changed the length in several frames"), Changed >= 3);
			}
			D.Options = FPersonalUIDeskOptions();
		}
	}
	SetShowNumbersForTests(false);
	PersonalUIScale::SetTestStep(0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudIndicatorsTest, "ACE.Personal.UI.Hud.Indicators",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudIndicatorsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	FACELinkStatus L;
	L.bConnected = true;
	TestEqual(TEXT("link: green"), LinkBand(L), EBand::Green);
	L.SecondsSinceLastPacket = 5.f;
	TestEqual(TEXT("link: no packets for 5 s, yellow"), LinkBand(L), EBand::Yellow);
	L.SecondsSinceLastPacket = 20.f;
	TestEqual(TEXT("link: 20 s, red"), LinkBand(L), EBand::Red);
	L.SecondsSinceLastPacket = 0.f;
	L.PacketLossPercent = 2.f;
	TestEqual(TEXT("link: 2% loss, yellow"), LinkBand(L), EBand::Yellow);
	L.PacketLossPercent = 10.f;
	TestEqual(TEXT("link: 10% loss, red"), LinkBand(L), EBand::Red);
	L.PacketLossPercent = 0.f;
	L.bHasPing = true;
	L.RoundTripSeconds = 0.3f;
	TestEqual(TEXT("link: 300 ms, yellow"), LinkBand(L), EBand::Yellow);
	L.RoundTripSeconds = 1.f;
	TestEqual(TEXT("link: 1 s, red"), LinkBand(L), EBand::Red);
	L.RoundTripSeconds = 0.05f;
	L.bConnected = false;
	TestEqual(TEXT("link: not connected, red"), LinkBand(L), EBand::Red);
	TestEqual(TEXT("burden 99%: green"), BurdenBand(0.99f), EBand::Green);
	TestEqual(TEXT("burden 100%: yellow"), BurdenBand(1.f), EBand::Yellow);
	TestEqual(TEXT("burden 199%: yellow"), BurdenBand(1.99f), EBand::Yellow);
	TestEqual(TEXT("burden 200%: red"), BurdenBand(2.f), EBand::Red);
	TestTrue(TEXT("capacity 150 x Strength"), FMath::IsNearlyEqual(BurdenRatio(15000, 100, 0), 1.f));
	TestTrue(TEXT("capacity with 5 augmentations: +150 x Strength"), FMath::IsNearlyEqual(BurdenRatio(30000, 100, 5), 1.f));
	TestTrue(TEXT("augmentations past 5 count as 5"), FMath::IsNearlyEqual(BurdenRatio(30000, 100, 9), 1.f));
	TArray<FACEActiveEnchantment> E;
	FACEActiveEnchantment Vitae = Ench(666, 1, 1, false, -1.f);
	Vitae.bVitae = true;
	FACEActiveEnchantment Cooldown = Ench(9, 2, 1, false, 5.f);
	Cooldown.bCooldown = true;
	E = {Vitae, Ench(666, 3, 1, false, -1.f), Cooldown, Ench(0x8001, 4, 1, false, 60.f)};
	FIndicators I = IndicatorsFrom(E, FACELinkStatus(), false, 1.f, 0.f, false);
	TestFalse(TEXT("vitae, spell 666, cooldowns and ids from 0x8000 are not harmful spells"), I.bHarmful || I.bBeneficial);
	E.Add(Ench(10, 5, 1, true, 60.f));
	I = IndicatorsFrom(E, FACELinkStatus(), false, 1.f, 0.f, false);
	TestTrue(TEXT("a beneficial spell lights blue"), I.bBeneficial && !I.bHarmful);
	E.Add(Ench(11, 6, 1, false, 60.f));
	I = IndicatorsFrom(E, FACELinkStatus(), true, 0.95f, 1.5f, true);
	TestTrue(TEXT("a harmful spell lights red; vitae; burden yellow; chess"), I.bHarmful && I.bVitae && I.Burden == EBand::Yellow && I.bChess);
	I = IndicatorsFrom(E, FACELinkStatus(), true, 0.999f, 0.f, false);
	TestFalse(TEXT("vitae at 0.999: no penalty"), I.bVitae);
	// Every symbol the rules give is in the theme.
	FPersonalUIStyle::SetDataDirForTests(FString());
	FIndicators All[3];
	All[1].Link = EBand::Yellow; All[1].bBeneficial = true; All[1].bHarmful = true; All[1].bVitae = true; All[1].Burden = EBand::Yellow; All[1].bChess = true;
	All[2].Link = EBand::Red; All[2].Burden = EBand::Red;
	for (const FIndicators& S : All)
	{
		for (int32 N = 0; N < NumIndicators; ++N)
		{
			const FName Piece = SymbolPiece(EIndicator(N), S);
			TestTrue(TEXT("the theme has ") + Piece.ToString(), FPersonalUIStyle::Get().HasPiece(Piece));
		}
	}
	TestEqual(TEXT("tooltips"), FString::Printf(TEXT("%s|%s|%s|%s|%s|%s|%s"), IndicatorLabel(EIndicator::Link), IndicatorLabel(EIndicator::Beneficial),
		IndicatorLabel(EIndicator::Harmful), IndicatorLabel(EIndicator::Vitae), IndicatorLabel(EIndicator::Burden), IndicatorLabel(EIndicator::Chess), IndicatorLabel(EIndicator::LogOff)),
		FString(TEXT("Link Status|Beneficial Spells in Effect|Harmful Spells in Effect|Vitae|Character Information|Chess|Log Off")));
	return true;
}

// The effects list: the filter, one per category, the order, the time format, the description, switching and closing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudEffectsTest, "ACE.Personal.UI.Hud.Effects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudEffectsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	const double Now = 1000.0;
	// The time left as the client counts it: Duration + StartTime - seconds since it arrived. Automation build B tabs (gvbz, 2026-12-07):
	// whole minutes, no seconds: "59 min", "<1 min" in the last minute, "1h 12m" from an hour.
	TestEqual(TEXT("time: 61 minutes"), TimeLeft(Ench(1, 1, 1, true, 3660.f, 0.f, Now), Now), FString(TEXT("1h 1m")));
	TestEqual(TEXT("time: 59 minutes 30 seconds"), TimeLeft(Ench(1, 1, 1, true, 3570.f, 0.f, Now), Now), FString(TEXT("59 min")));
	TestEqual(TEXT("time: 60 seconds"), TimeLeft(Ench(1, 1, 1, true, 60.f, 0.f, Now), Now), FString(TEXT("1 min")));
	TestEqual(TEXT("time: 59 seconds"), TimeLeft(Ench(1, 1, 1, true, 59.f, 0.f, Now), Now), FString(TEXT("<1 min")));
	TestEqual(TEXT("time: 2 minutes 5 seconds"), TimeLeft(Ench(1, 1, 1, true, 125.f, 0.f, Now), Now), FString(TEXT("2 min")));
	TestEqual(TEXT("time: an hour"), TimeLeft(Ench(1, 1, 1, true, 3600.f, 0.f, Now), Now), FString(TEXT("1h 0m")));
	TestEqual(TEXT("time: the server's StartTime (time spent) counts"), TimeLeft(Ench(1, 1, 1, true, 3600.f, -60.f, Now), Now), FString(TEXT("59 min")));
	TestEqual(TEXT("time: seconds since it arrived count"), TimeLeft(Ench(1, 1, 1, true, 90.f, 0.f, Now - 30.0), Now), FString(TEXT("1 min")));
	TestEqual(TEXT("time: permanent is blank"), TimeLeft(Ench(1, 1, 1, true, -1.f, 0.f, Now), Now), FString());
	TestEqual(TEXT("time: run out is blank"), TimeLeft(Ench(1, 1, 1, true, 10.f, 0.f, Now - 20.0), Now), FString());
	TestEqual(TEXT("time: 15 hours 37 minutes 58 seconds"), TimeLeft(Ench(1, 1, 1, true, 56278.f, 0.f, Now), Now), FString(TEXT("15h 37m")));
	TestTrue(TEXT("the minutes: 61, 59, 1, 0; none for a permanent one"), MinutesLeft(Ench(1, 1, 1, true, 3660.f, 0.f, Now), Now) == 61
		&& MinutesLeft(Ench(1, 1, 1, true, 3570.f, 0.f, Now), Now) == 59 && MinutesLeft(Ench(1, 1, 1, true, 60.f, 0.f, Now), Now) == 1
		&& MinutesLeft(Ench(1, 1, 1, true, 59.f, 0.f, Now), Now) == 0 && MinutesLeft(Ench(1, 1, 1, true, -1.f, 0.f, Now), Now) == INDEX_NONE);
	// One per category: the stronger; on equal power, the one applied later.
	TArray<FACEActiveEnchantment> All = {Ench(1, 7, 3, true, 60.f, 0.f, Now), Ench(2, 7, 5, true, 60.f, 0.f, Now), Ench(3, 8, 4, true, 60.f, 0.f, Now - 5.0),
		Ench(4, 8, 4, true, 60.f, 0.f, Now), Ench(5, 9, 1, false, 60.f, 0.f, Now), Ench(6, 10, 1, true, -1.f, 0.f, Now)};
	FACEActiveEnchantment Vitae = Ench(7, 11, 1, false, -1.f);
	Vitae.bVitae = true;
	All.Add(Vitae);
	const TArray<FACEActiveEnchantment> W = Winners(All);
	TArray<int32> Ids;
	for (const FACEActiveEnchantment& E : W) Ids.Add(E.SpellId);
	TestTrue(TEXT("the stronger of a category"), Ids.Contains(2) && !Ids.Contains(1));
	TestTrue(TEXT("equal power: the later"), Ids.Contains(4) && !Ids.Contains(3));
	TestFalse(TEXT("vitae left out"), Ids.Contains(7));
	TMap<int32, FString> Names = {{2, TEXT("beta")}, {4, TEXT("Alpha")}, {5, TEXT("Curse")}, {6, TEXT("Zed")}};
	auto NameOf = [&Names](int32 Id) { return Names.FindRef(Id); };
	TArray<FEffectRow> Rows = EffectRows(All, EEffects::Beneficial, NameOf, Now, true);
	TArray<FString> Order;
	for (const FEffectRow& R : Rows) Order.Add(R.Name + TEXT("=") + R.Time);
	TestEqual(TEXT("beneficial, by name case-sensitive, times"), FString::Join(Order, TEXT("|")), FString(TEXT("Alpha=1 min|Zed=|beta=1 min")));
	Rows = EffectRows(All, EEffects::Harmful, NameOf, Now, false);
	TestTrue(TEXT("harmful: only the harmful one, no times without Display Spell Durations"), Rows.Num() == 1 && Rows[0].Name == TEXT("Curse") && Rows[0].Time.IsEmpty());

	// The window: one window, the two lists switch it, the same again closes it; a row selected; the description.
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: the window part skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudEffects"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	D.SetScreen(FIntPoint(1400, 900), 100);
	SetCharacterForTests(TEXT("test/effects"));
	SetRefSpells(FPlatformTime::Seconds());
	ToggleEffects(EEffects::Beneficial, TEXT("test"));
	TestEqual(TEXT("opened on the beneficial list"), ShownEffects(), EEffects::Beneficial);
	TestEqual(TEXT("its title"), FString(D.FindSpec(EffectsId) ? D.FindSpec(EffectsId)->Title : FString()), FString(TEXT("Beneficial Spells in Effect")));
	ToggleEffects(EEffects::Harmful, TEXT("test"));
	TestEqual(TEXT("switched to harmful, one window"), ShownEffects(), EEffects::Harmful);
	TestEqual(TEXT("the harmful title"), FString(D.FindSpec(EffectsId)->Title), FString(TEXT("Harmful Spells in Effect")));
	ToggleEffects(EEffects::Harmful, TEXT("test"));
	TestEqual(TEXT("the same list again closes it"), ShownEffects(), EEffects::None);
	TestFalse(TEXT("the window is closed"), PersonalUIWindows::IsOpen(EffectsId));
	ToggleEffects(EEffects::Beneficial, TEXT("test"));
	FHitScene Scene(DeskRoot(), FIntPoint(1400, 900));
	Scene.Paint();
	const TSharedPtr<SPersonalUIEffects> E = SPersonalUIEffects::FindIn(PersonalUIWindows::Find(EffectsId)->GetContent());
	if (TestTrue(TEXT("the effects content"), E.IsValid()))
	{
		TestEqual(TEXT("sixteen rows"), E->GetRows().Num(), 16);
		TestEqual(TEXT("nothing selected: Select a Spell"), E->GetHint(), FString(TEXT("Select a Spell")));
		// A click on a row through the widget selects it.
		const FIntRect Row = RectOf(E->GetRow(11));
		const TSharedPtr<SWidget> Took = Scene.Click(Middle(Row));
		TestTrue(TEXT("the click is the row's"), Took == E->GetRow(11));
		TestEqual(TEXT("the row selected"), SpellName(SelectedSpell()), FString(TEXT("Swordsman's Gift")));
		E->Tick(E->GetCachedGeometry(), 0.0, 0.016f);
		TestTrue(TEXT("the description shows the name and the text"), E->GetNameBox().IsValid() && E->GetTextBox().IsValid() && E->GetHint().IsEmpty());
		// Automation build B tabs: a row's time text is built again only when its minute changes, the same text in between.
		{
			const TArray<FACEActiveEnchantment> Ref = Enchantments();
			const FACEActiveEnchantment* Timed = nullptr;
			for (const FEffectRow& R : E->GetRows())
			{
				const FACEActiveEnchantment* X = Ref.FindByPredicate([&R](const FACEActiveEnchantment& Each) { return Each.SpellId == R.SpellId && Each.Duration > 300.f; });
				Timed = Timed ? Timed : X;
			}
			if (TestTrue(TEXT("a row with a time"), Timed != nullptr))
			{
				// From half a second after a minute began to drop (59.5 seconds before the next minute).
				const double Clock = FPlatformTime::Seconds();
				const double Left = double(Timed->Duration) + double(Timed->StartTime) - FMath::Max(0.0, Clock - Timed->ReceivedAt);
				const double Base = Clock + (Left - 60.0 * FMath::FloorToDouble(Left / 60.0)) + 0.5;
				E->SetNowForTests(Base);
				const FText First = E->TimeTextOf(Timed->SpellId);
				const int32 Builds = E->GetTimeTextBuilds();
				bool bSame = true;
				for (const double Later : {0.25, 10.0, 30.0, 59.0})
				{
					E->SetNowForTests(Base + Later);
					bSame &= E->TimeTextOf(Timed->SpellId).IdenticalTo(First);
				}
				TestTrue(TEXT("inside a minute: no new text, the same one"), bSame && E->GetTimeTextBuilds() == Builds);
				E->SetNowForTests(Base + 59.75);
				const FText Next = E->TimeTextOf(Timed->SpellId);
				TestTrue(TEXT("its minute changed: built once, a minute less"), E->GetTimeTextBuilds() == Builds + 1 && !Next.IdenticalTo(First)
					&& Next.ToString() != First.ToString() && !Next.ToString().Contains(TEXT(":")));
				AddInfo(FString::Printf(TEXT("the row's text: '%s', then '%s'"), *First.ToString(), *Next.ToString()));
				E->SetNowForTests({});
			}
		}
		// Automation build 3 second changes: a row's menu has Examine alone; it opens the spell's examine window.
		{
			TArray<int32> Examined;
			PersonalUISpells::FEnv SpellEnv;
			SpellEnv.Examine = [&Examined](int32 Id) { Examined.Add(Id); return true; };
			PersonalUISpells::SetEnvForTests(&SpellEnv);
			const int32 RowSpell = E->GetRows()[3].SpellId;
			TestTrue(TEXT("a row's menu opens"), E->OpenRowMenu(RowSpell, FVector2D(Middle(RectOf(E->GetRow(3))))));
			const TSharedPtr<SPersonalUIMenu> RowMenu = E->GetMenu();
			TestTrue(TEXT("its one row: Examine"), RowMenu.IsValid() && RowMenu->GetItems().Num() == 1 && RowMenu->GetItems()[0].Text == TEXT("Examine"));
			TestEqual(TEXT("the right click selects the row"), SelectedSpell(), RowSpell);
			if (RowMenu)
			{
				RowMenu->Pick(0);
			}
			TestEqual(TEXT("Examine: the spell's examine window"), Examined, TArray<int32>({RowSpell}));
			TestFalse(TEXT("no menu for a spell that is not in the list"), E->OpenRowMenu(987654, FVector2D(10.0, 10.0)));
			if (E->GetMenuAnchor())
			{
				E->GetMenuAnchor()->Close();
			}
			PersonalUISpells::SetEnvForTests(nullptr);
			SelectSpell(E->GetRows()[11].SpellId, TEXT("test"));
			E->Tick(E->GetCachedGeometry(), 0.0, 0.016f);
		}
		// A spell that runs out: gone from the list, the selection with it.
		TArray<FACEActiveEnchantment> Fewer = Enchantments();
		Fewer.RemoveAll([](const FACEActiveEnchantment& X) { return X.SpellId == 1011; });
		SetEnchantmentsForTests(Fewer);
		E->Refresh();
		TestEqual(TEXT("fifteen rows"), E->GetRows().Num(), 15);
		TestEqual(TEXT("the selected spell gone: none selected"), SelectedSpell(), 0);
		SetEnchantmentsForTests(TArray<FACEActiveEnchantment>());
		E->Refresh();
		TestEqual(TEXT("an empty list says so"), E->GetHint(), FString(TEXT("There are no spells in effect.")));
	}
	// The Close button closes it.
	SetRefSpells(FPlatformTime::Seconds());
	Scene.Paint();
	const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(EffectsId);
	if (TestTrue(TEXT("the frame"), Frame && Frame->GetWindow() && Frame->GetWindow()->GetCloseButton()))
	{
		Scene.Click(Middle(RectOf(Frame->GetWindow()->GetCloseButton())));
		TestEqual(TEXT("Close: closed"), ShownEffects(), EEffects::None);
	}
	return true;
}

// Link status: the values, the window, the pings.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudLinkTest, "ACE.Personal.UI.Hud.LinkStatus",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudLinkTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	FACELinkStatus S;
	S.PacketLossPercent = 0.f;
	S.bHasPing = true;
	S.RoundTripSeconds = 0.093f;
	FLinkValues V = LinkValues(S);
	TestEqual(TEXT("loss"), V.Loss, FString(TEXT("0.00%")));
	TestEqual(TEXT("ping"), V.Ping, FString(TEXT("93 ms")));
	S.PacketLossPercent = 2.5f;
	S.bHasPing = false;
	V = LinkValues(S);
	TestEqual(TEXT("loss 2.50%"), V.Loss, FString(TEXT("2.50%")));
	TestEqual(TEXT("no ping: ????"), V.Ping, FString(TEXT("????")));
	if (!FSlateApplication::IsInitialized())
	{
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudLink"));
	PersonalUIScale::SetTestStep(100);
	PersonalUIWindows::Desk().SetScreen(FIntPoint(1400, 900), 100);
	SetCharacterForTests(TEXT("test/link"));
	ToggleLink(TEXT("test"));
	TestTrue(TEXT("open"), IsLinkOpen());
	TestEqual(TEXT("its title"), FString(PersonalUIWindows::Desk().FindSpec(LinkId)->Title), FString(TEXT("Link Status")));
	TestEqual(TEXT("338 by 339"), PersonalUIWindows::Desk().Rect(LinkId).Size(), FIntPoint(338, 339));
	// Package check (2026-12-12): the line above Packet Loss is 2 px at every step, as its art: 1 or 3 px drew one of its rows half gold, half dark.
	for (int32 Step = PersonalUISizes::MinStep; Step <= PersonalUISizes::MaxStep; ++Step)
	{
		PersonalUIScale::SetTestStep(Step);
		const TSharedRef<SPersonalUILinkStatus> Link = SNew(SPersonalUILinkStatus);
		const FIntRect Rule = PersonalUIPlacedRect::Of(Link->GetPiece(TEXT("rule")));
		TestEqual(FString::Printf(TEXT("%d%%: the line's height"), Step), Rule.Height(), 2);
		TestEqual(FString::Printf(TEXT("%d%%: its art's height"), Step), FPersonalUIStyle::Get().ManifestSizeAt(TEXT("hairline"), Step).Y, 2);
	}
	PersonalUIScale::SetTestStep(100);
	ToggleLink(TEXT("test"));
	TestFalse(TEXT("the same again closes it"), IsLinkOpen());
	return true;
}

// Notices: which, order, count, timing, fade, place.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudNoticesTest, "ACE.Personal.UI.Hud.Notices",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudNoticesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	FNotices N;
	N.Add(TEXT("One  "), 10.0);
	N.Add(TEXT("Two"), 11.0);
	TArray<FNoticeShown> S = N.Shown(11.0);
	TestTrue(TEXT("newest on top, trimmed"), S.Num() == 2 && S[0].Text == TEXT("Two") && S[1].Text == TEXT("One"));
	N.Add(TEXT("Two"), 12.0);
	TestEqual(TEXT("an identical repeat refreshes the top line"), N.Num(), 2);
	N.Add(TEXT("One"), 12.5);
	TestEqual(TEXT("not identical to the top line: a new line"), N.Num(), 3);
	N.Add(TEXT("Four"), 13.0);
	N.Add(TEXT("Five"), 13.0);
	TestEqual(TEXT("four at most"), N.Num(), MaxNotices);
	N.Add(TEXT("   "), 13.0);
	TestEqual(TEXT("an empty notice adds nothing"), N.Num(), MaxNotices);
	FNotices T;
	T.Add(TEXT("A"), 0.0);
	TestTrue(TEXT("full for 4 s"), FMath::IsNearlyEqual(T.Shown(3.99)[0].Opacity, 1.f));
	TestTrue(TEXT("half way through the fade"), FMath::IsNearlyEqual(T.Shown(4.5)[0].Opacity, 0.5f, 0.01f));
	TestEqual(TEXT("gone after 5 s"), T.Shown(5.0).Num(), 0);
	FPersonalNewInterface::SetActive(false);
	Notices().Reset();
	TestFalse(TEXT("the new interface off: retail's notice"), TakeNotice(TEXT("x")));
	FPersonalNewInterface::SetActive(true);
	TestTrue(TEXT("the new interface on: the own notices take it"), TakeNotice(TEXT("You have used this command too recently!")));
	TestEqual(TEXT("its line on top"), TopNotice(), FString(TEXT("You have used this command too recently!")));
	FPersonalNewInterface::SetActive(false);
	Notices().Reset();
	// The place: 18 from the top; under the vitals (6) when they are at the top center.
	TestEqual(TEXT("no vitals at the top: 18"), NoticeTopCss(FIntRect(10, 500, 174, 546), 1920, 100), 18.f);
	TestEqual(TEXT("vitals at the top center: under them"), NoticeTopCss(FIntRect(878, 12, 1042, 58), 1920, 100), 64.f);
	TestTrue(TEXT("the client's color"), NoticeColor().Equals(FLinearColor(1.f, 0.9f, 0.2f)));
	return true;
}

// The world tooltip: its place, the Display 3D Tooltips rule, one offset for every own tooltip.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudTooltipTest, "ACE.Personal.UI.Hud.Tooltip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudTooltipTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	// Fixes before the merge (2026-12-01): one offset for every tooltip, from the cursor's picture (here retail's pointer, 15 by 28) and
	// a gap of 2 css px; it was 14 by 22 css px.
	PersonalUITipPlace::SetCursorReachForTests(FVector2D(15.0, 28.0));
	ON_SCOPE_EXIT { PersonalUITipPlace::SetCursorReachForTests({}); };
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		TestEqual(At + TEXT("one offset: the cursor's reach and the gap"), PersonalUITipPlace::OffsetPx(Step), FVector2D(15.0 + Css(2.f, Step), 28.0 + Css(2.f, Step)));
		TestEqual(At + TEXT("the target bar's offset is the same"), PersonalUITargetToolbar::TipOffsetPx(Step), PersonalUITipPlace::OffsetPx(Step));
		const FSlateRect Screen(0.f, 0.f, 1920.f, 1080.f);
		TestEqual(At + TEXT("beside the pointer"), TipPlace(FVector2D(500.0, 400.0), FVector2D(184.0, 29.0), Screen, Step), FVector2D(500.0, 400.0) + PersonalUITipPlace::OffsetPx(Step));
		const FVector2D Edge = TipPlace(FVector2D(1900.0, 1070.0), FVector2D(184.0, 29.0), Screen, Step);
		TestTrue(At + TEXT("kept on screen"), Edge.X + 184.0 <= 1920.0 && Edge.Y + 29.0 <= 1080.0);
	}
	FHudFixture Fixture(TEXT("PersonalUIHudTooltip"));
	SetHoverNameOnForTests(true);
	TestTrue(TEXT("the new interface takes the hover name"), TakeHoverName(TEXT("+Gvbz"), FVector2D(10.0, 10.0)));
	TestEqual(TEXT("the raw name, as today"), HoverName(), FString(TEXT("+Gvbz")));
	SetHoverNameOnForTests(false);
	TestTrue(TEXT("Display 3D Tooltips off: still taken (retail's stays hidden)"), TakeHoverName(TEXT("Drudge"), FVector2D(10.0, 10.0)));
	TestEqual(TEXT("Display 3D Tooltips off: no hover name"), HoverName(), FString());
	SetHoverNameOnForTests(true);
	TakeHoverName(TEXT("Drudge"), FVector2D(10.0, 10.0));
	GFrameCounter += 2;
	TestEqual(TEXT("not handed over for a frame (over the interface, mouse look): gone"), HoverName(), FString());
	FPersonalNewInterface::SetActive(false);
	TestFalse(TEXT("the new interface off: retail's tooltip"), TakeHoverName(TEXT("Drudge"), FVector2D(10.0, 10.0)));
	return true;
}

// The world hover name while Thwargle's hidden-world mode (Alt+H) is on: none; the name again when the world shows. The hook still takes
// it (retail's tooltip stays hidden), and nothing is kept from the hidden frames.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudHoverHiddenWorldTest, "ACE.Personal.UI.Hud.HoverHiddenWorld",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudHoverHiddenWorldTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	FHudFixture Fixture(TEXT("PersonalUIHudHoverHiddenWorld"));
	SetHoverNameOnForTests(true);
	ON_SCOPE_EXIT { SetHoverNameOnForTests({}); };
	TakeHoverName(TEXT("Drudge"), FVector2D(10.0, 10.0));
	TestEqual(TEXT("the world shown: the name"), HoverName(), FString(TEXT("Drudge")));
	TestTrue(TEXT("the world hidden: still taken (retail's tooltip stays hidden)"), TakeHoverName(TEXT("Drudge"), FVector2D(10.0, 10.0), true));
	TestEqual(TEXT("the world hidden: no name"), HoverName(), FString());
	++GFrameCounter;
	TakeHoverName(TEXT("Drudge"), FVector2D(10.0, 10.0), true);
	TestEqual(TEXT("the next hidden frame: no name"), HoverName(), FString());
	++GFrameCounter;
	TakeHoverName(TEXT("Drudge"), FVector2D(12.0, 10.0), false);
	TestEqual(TEXT("the world shown again: the name is back"), HoverName(), FString(TEXT("Drudge")));
	return true;
}

// The retail pieces: registered as replaced while the new interface is on, back when it is off.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudReplacedTest, "ACE.Personal.UI.Hud.Replaced",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudReplacedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	FHudFixture Fixture(TEXT("PersonalUIHudReplaced"));
	const TArray<FString> Replaced = FPersonalNewInterface::ReplacedWindows();
	for (const TCHAR* Name : ReplacedRetailWindows())
	{
		TestTrue(FString(Name) + TEXT(": registered"), Replaced.Contains(Name));
		TestTrue(FString(Name) + TEXT(": hidden with the new interface on"), FPersonalNewInterface::IsWindowReplaced(Name));
	}
	TestTrue(TEXT("the power bar window (jump meter, Advanced power bar) is replaced (run 2)"), FPersonalNewInterface::IsWindowReplaced(TEXT("RootGameplay_PowerBar_Field")));
	TestTrue(TEXT("the takeovers of the effects and link status pages"), FPersonalNewInterface::HasPageTakeover(TEXT("PositiveEffectsPanel_Field"))
		&& FPersonalNewInterface::HasPageTakeover(TEXT("NegativeEffectsPanel_Field")) && FPersonalNewInterface::HasPageTakeover(TEXT("LinkStatusPanel_Field")));
	TestFalse(TEXT("no takeover of the vitae page (retail's vitae page opens)"), FPersonalNewInterface::HasPageTakeover(TEXT("VitaePanel_Field")));
	FPersonalNewInterface::SetActive(false);
	for (const TCHAR* Name : ReplacedRetailWindows())
	{
		TestFalse(FString(Name) + TEXT(": back with the new interface off"), FPersonalNewInterface::IsWindowReplaced(Name));
	}
	FPersonalNewInterface::SetActive(true);
	return true;
}

// Clicks and keys through the widgets and retail's own paths (a real binder from the DAT layout): the vitals, each indicator, Log Off
// and its question, the two effects keys and the link status key, a row selected.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudClicksTest, "ACE.Personal.UI.Hud.Clicks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudClicksTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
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
	FHudFixture Fixture(TEXT("PersonalUIHudClicks"));
	ON_SCOPE_EXIT
	{
		SetBinderForTests(nullptr);
		Binder->Shutdown();
		Canvas->SetGameplayBinder(nullptr);
		Manager->Shutdown();
		Dat->Deinitialize();
	};
	SetBinderForTests(Binder);
	// As in the game: the Character section's takeovers (retail's Character Information page opens nothing with the new interface).
	PersonalUICharacter::RegisterTakeover();
	ON_SCOPE_EXIT { PersonalUICharacter::UnregisterTakeover(); };
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FIntPoint Screen(1400, 900);
	D.SetScreen(Screen, 100);
	SetCharacterForTests(TEXT("test/clicks"));
	SetVertical(false);
	SetRefSpells(FPlatformTime::Seconds());
	OpenPiecesForTests();
	D.MoveTo(VitalsId, FIntPoint(600, 20));
	D.MoveTo(StatusId, FIntPoint(600, 800));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();

	// The vitals: a click shows the numbers (retail's own setting), another hides them.
	const bool bBefore = ShowNumbers();
	const TSharedPtr<SWidget> Took = Scene.Click(Middle(D.Rect(VitalsId)));
	TestTrue(TEXT("the vitals' click is theirs"), Took.IsValid() && Took->GetType() == FName(TEXT("SPersonalUIVitals")));
	TestEqual(TEXT("a click toggles retail's numbers setting"), ShowNumbers(), !bBefore);
	TestEqual(TEXT("through retail's own click on its meter"), ClicksForTests().Num() ? ClicksForTests()[0] : FString(), FString(TEXT("retail HealthMeter")));
	bool bSaved = false;
	GConfig->GetBool(TEXT("ACEClient"), TEXT("ShowVitalNumbers"), bSaved, GGameUserSettingsIni);
	TestEqual(TEXT("saved as retail saves it"), bSaved, !bBefore);
	Scene.Click(Middle(D.Rect(VitalsId)));
	TestEqual(TEXT("again: back"), ShowNumbers(), bBefore);
	// Unlocked, a press on the vials is still the click; on the frame's edge it sizes.
	D.Options.bUiLocked = false;
	Scene.Click(Middle(D.Rect(VitalsId)));
	TestEqual(TEXT("unlocked: the vials' click still toggles"), ShowNumbers(), !bBefore);
	// 2026-11-29 (gvbz): unlocked, a drag that starts on the vials moves the window; the vials let go of the press and the numbers stay
	// as they were. Within the threshold it is still the click. 2026-11-30: kept for the vitals only (every other piece moves by its
	// head or free part).
	{
		const FPersonalUIWindowSpec* VitalsSpec = D.FindSpec(VitalsId);
		TestTrue(TEXT("the vitals move from anywhere"), VitalsSpec && VitalsSpec->bMoveFromAnywhere);
		const TSharedPtr<SPersonalUIVitals> Vitals = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
		const FIntPoint Before = D.Rect(VitalsId).Min;
		PreprocessedDrag(Scene, Middle(D.Rect(VitalsId)), FIntPoint(50, 30));
		TestEqual(TEXT("unlocked: a drag on the vials moves the vitals"), D.Rect(VitalsId).Min - Before, FIntPoint(50, 30));
		TestEqual(TEXT("unlocked: the drag does not switch the numbers"), ShowNumbers(), !bBefore);
		TestTrue(TEXT("unlocked: the vials let go of the press"), Vitals && !Vitals->IsPressedForTests());
		PreprocessedDrag(Scene, Middle(D.Rect(VitalsId)), FIntPoint(PersonalUIPressMove::ThresholdPx() - 2, 0));
		TestEqual(TEXT("unlocked: within the threshold the window stays"), D.Rect(VitalsId).Min - Before, FIntPoint(50, 30));
		TestEqual(TEXT("unlocked: and it is the click"), ShowNumbers(), bBefore);
		Scene.Click(Middle(D.Rect(VitalsId)));
		D.MoveTo(VitalsId, Before);
		Scene.Paint();
	}
	D.Options = FPersonalUIDeskOptions();
	Scene.Click(Middle(D.Rect(VitalsId)));

	const TSharedPtr<SPersonalUIStatusBar> Bar = SPersonalUIStatusBar::FindIn(PersonalUIWindows::Find(StatusId)->GetContent());
	if (!TestTrue(TEXT("the status bar"), Bar.IsValid()))
	{
		return false;
	}
	auto ClickButton = [&](EIndicator I)
	{
		ClearClicksForTests();
		const TSharedPtr<SWidget> W = Scene.Click(Middle(RectOf(Bar->GetButton(I))));
		TestTrue(FString(IndicatorLabel(I)) + TEXT(": the click is the button's"), W == Bar->GetButton(I));
		return ClicksForTests().Num() ? ClicksForTests().Last() : FString();
	};
	// Beneficial and Harmful: retail's indicator clicks; its TogglePanelPage reaches the takeover, which opens, switches and closes.
	TestEqual(TEXT("Beneficial: retail's indicator"), ClickButton(EIndicator::Beneficial), FString(TEXT("retail PositiveEffectsIndicator")));
	TestEqual(TEXT("Beneficial: the window on the beneficial list"), ShownEffects(), EEffects::Beneficial);
	ClickButton(EIndicator::Harmful);
	TestEqual(TEXT("Harmful: switched"), ShownEffects(), EEffects::Harmful);
	ClickButton(EIndicator::Harmful);
	TestEqual(TEXT("Harmful again: closed"), ShownEffects(), EEffects::None);
	TestFalse(TEXT("retail's effects pages stay closed"), FPersonalNewInterface::IsRetailElementShown(Binder, TEXT("PositiveEffectsPanel_Field")) || FPersonalNewInterface::IsRetailElementShown(Binder, TEXT("NegativeEffectsPanel_Field")));
	// Link: the own window.
	TestEqual(TEXT("Link: retail's indicator"), ClickButton(EIndicator::Link), FString(TEXT("retail LinkStatusIndicator")));
	TestTrue(TEXT("Link: the own window"), IsLinkOpen());
	TestFalse(TEXT("Link: retail's page stays closed"), FPersonalNewInterface::IsRetailElementShown(Binder, TEXT("LinkStatusPanel_Field")));
	ClickButton(EIndicator::Link);
	TestFalse(TEXT("Link again: closed"), IsLinkOpen());
	// The windows' convention (2026-11-30, gvbz: af72b9dd4's drag from anywhere taken back for every piece but the vitals): unlocked, a
	// drag that starts on a button is the button's (released off it: nothing) and the status bar stays; a click on it acts; a drag on
	// its free part (the ground between the buttons) moves it.
	{
		D.Options.bUiLocked = false;
		const FPersonalUIWindowSpec* StatusSpec = D.FindSpec(StatusId);
		TestTrue(TEXT("the status bar does not move from anywhere (only the vitals do)"), StatusSpec && !StatusSpec->bMoveFromAnywhere);
		const FIntPoint Before = D.Rect(StatusId).Min;
		ClearClicksForTests();
		PreprocessedDrag(Scene, Middle(RectOf(Bar->GetButton(EIndicator::Link))), FIntPoint(-80, -40));
		TestEqual(TEXT("unlocked: a drag on the Link button: the status bar stays"), D.Rect(StatusId).Min, Before);
		TestTrue(TEXT("unlocked: the button released off it does nothing"), ClicksForTests().Num() == 0 && !IsLinkOpen());
		PreprocessedDrag(Scene, Middle(RectOf(Bar->GetButton(EIndicator::Link))), FIntPoint(1, 1));
		TestTrue(TEXT("unlocked: a click on the button acts (the Link window), the bar stays"), IsLinkOpen() && D.Rect(StatusId).Min == Before);
		PreprocessedDrag(Scene, Middle(RectOf(Bar->GetButton(EIndicator::Link))), FIntPoint(0, 0));
		TestFalse(TEXT("unlocked: and again closes it"), IsLinkOpen());
		// The free part: a point of the bar's box as far from every button as there is.
		const FIntRect Whole = RectOf(Bar);
		TArray<FIntRect> Buttons;
		for (int32 I = 0; I < NumIndicators; ++I)
		{
			if (Bar->GetButton(EIndicator(I)) && Bar->GetButton(EIndicator(I))->GetVisibility().IsVisible())
			{
				Buttons.Add(RectOf(Bar->GetButton(EIndicator(I))));
			}
		}
		FIntPoint Free(-1, -1);
		int32 Best = -1;
		for (int32 Y = Whole.Min.Y + 2; Y < Whole.Max.Y - 2; ++Y)
		{
			for (int32 X = Whole.Min.X + 2; X < Whole.Max.X - 2; ++X)
			{
				int32 Room = MAX_int32;
				for (const FIntRect& R : Buttons)
				{
					const int32 DX = FMath::Max3(R.Min.X - X, 0, X - R.Max.X), DY = FMath::Max3(R.Min.Y - Y, 0, Y - R.Max.Y);
					Room = FMath::Min(Room, FMath::Max(DX, DY));
				}
				if (Room > Best)
				{
					Best = Room;
					Free = FIntPoint(X, Y);
				}
			}
		}
		TestTrue(FString::Printf(TEXT("a free point of the status bar (%d px from the nearest button)"), Best), Best >= 1);
		ClearClicksForTests();
		PreprocessedDrag(Scene, Free, FIntPoint(-80, -40));
		TestEqual(TEXT("unlocked: a drag on the status bar's free part moves it"), D.Rect(StatusId).Min - Before, FIntPoint(-80, -40));
		TestEqual(TEXT("unlocked: and no button acts"), ClicksForTests().Num(), 0);
		D.MoveTo(StatusId, Before);
		D.Options = FPersonalUIDeskOptions();
		Scene.Paint();
	}
	// Vitae: retail's vitae page (for now); a second click closes it.
	TestEqual(TEXT("Vitae: retail's indicator"), ClickButton(EIndicator::Vitae), FString(TEXT("retail VitaeIndicator")));
	TestTrue(TEXT("Vitae: retail's vitae page"), FPersonalNewInterface::IsRetailElementShown(Binder, TEXT("VitaePanel_Field")));
	ClickButton(EIndicator::Vitae);
	TestFalse(TEXT("Vitae again: closed"), FPersonalNewInterface::IsRetailElementShown(Binder, TEXT("VitaePanel_Field")));
	// Burden (2026-11-29): the Character section on the page it last showed (the key page, Skills, the first time); a second click closes it.
	PersonalUIMenu::SetLastShownPageForTests(PersonalUIMenu::FindSection(TEXT("Character")), INDEX_NONE);
	TestEqual(TEXT("Character Information: the Character section on its key page"), ClickButton(EIndicator::Burden), FString(TEXT("section Character Skills")));
	TestFalse(TEXT("Character Information: retail's page stays closed"), FPersonalNewInterface::IsRetailElementShown(Binder, TEXT("CharacterInfoPanel_Field")));
	PersonalUIMenu::CloseAll(TEXT("test"));
	// Chess: retail's page.
	TestEqual(TEXT("Chess: retail's indicator"), ClickButton(EIndicator::Chess), FString(TEXT("retail MiniGameIndicator")));
	ClickButton(EIndicator::Chess);
	// Log Off: the question first; Cancel does nothing; Ok is retail's own log off click.
	FString Asked;
	FString Answer = TEXT("Cancel");
	SetAskForTests([&Asked, &Answer](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
	{
		Asked = Form.Title + TEXT("|") + Form.Text + TEXT("|") + FString::Join(Form.ShownButtons(), TEXT(","));
		OnAnswer(Answer);
	});
	TestEqual(TEXT("Log Off asks first"), ClickButton(EIndicator::LogOff), FString(TEXT("question Log Off")));
	TestEqual(TEXT("the question"), Asked, FString(TEXT("Log Off|This will exit your character from the game world.|Ok,Cancel")));
	TestFalse(TEXT("Cancel: no log off"), ClicksForTests().Contains(TEXT("retail LogoffButton")));
	Answer = TEXT("Ok");
	ClickButton(EIndicator::LogOff);
	TestTrue(TEXT("Ok: retail's own log off click"), ClicksForTests().Contains(TEXT("retail LogoffButton")));
	// Each button's tooltip after the pointer rests on it: its name.
	Scene.Hover(Middle(RectOf(Bar->GetButton(EIndicator::Harmful))));
	Bar->ShowTipFor(EIndicator::Harmful, FVector2D(Middle(RectOf(Bar->GetButton(EIndicator::Harmful)))));
	TestEqual(TEXT("the tooltip's text"), Bar->GetOpenTip(), FString(TEXT("Harmful Spells in Effect")));
	Bar->CloseTip();
	// The keys: retail's key handler calls ToggleGameplayPanel (no default key; the page's takeover): open, switch, close.
	FPersonalNewInterface::ToggleKeyForTests(Binder, TEXT("PositiveEffectsPanel_Field"));
	TestEqual(TEXT("the Beneficial key opens it"), ShownEffects(), EEffects::Beneficial);
	FPersonalNewInterface::ToggleKeyForTests(Binder, TEXT("NegativeEffectsPanel_Field"));
	TestEqual(TEXT("the Harmful key switches it"), ShownEffects(), EEffects::Harmful);
	FPersonalNewInterface::ToggleKeyForTests(Binder, TEXT("NegativeEffectsPanel_Field"));
	TestEqual(TEXT("the Harmful key again closes it"), ShownEffects(), EEffects::None);
	FPersonalNewInterface::ToggleKeyForTests(Binder, TEXT("LinkStatusPanel_Field"));
	TestTrue(TEXT("the Link Status key opens it"), IsLinkOpen());
	FPersonalNewInterface::ToggleKeyForTests(Binder, TEXT("LinkStatusPanel_Field"));
	TestFalse(TEXT("the Link Status key again closes it"), IsLinkOpen());
	// The keys' commands are on the Keybinds page with their names.
	TArray<FString> Labels;
	for (const PersonalUIKeybinds::FCommand& C : PersonalUIKeybinds::Commands())
	{
		Labels.Add(C.Label);
	}
	TestTrue(TEXT("Keybinds: Beneficial Spells in Effect, Harmful Spells in Effect, Link Status"), Labels.Contains(TEXT("Beneficial Spells in Effect"))
		&& Labels.Contains(TEXT("Harmful Spells in Effect")) && Labels.Contains(TEXT("Link Status")));
	return true;
}

// --- Pictures ----------------------------------------------------------------------------------------------------------------------

// The pieces against the palette's references at every step (strict at 100%), and the vitals' numbers centered on their vials.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudPicturesTest, "ACE.Personal.UI.Hud.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	const TSharedPtr<FJsonObject> Rects = LoadRects(TEXT("hud_rects.json"));
	if (!Rects)
	{
		AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/hud_rects.json) are not on this computer: nothing to compare."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudPictures"));
	SetCharacterForTests(TEXT("test/pictures"));
	const FString Out = PictureDir() / TEXT("Hud");
	TArray<FString> Summary = {TEXT("Picture | step | worst rect (px, piece) | pixels outside the text and icons: mean, share > 24 | sizes")};
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const double Now = 50000.0;
	struct FShot
	{
		const TCHAR* Name;
		const TCHAR* Window;
	};
	// After-merge build 2: the vitals in their four forms, and each with its two buttons shown (Quick-show held).
	const FShot Shots[] = {{TEXT("Vitals_Horizontal"), VitalsId}, {TEXT("Vitals_Vertical"), VitalsId}, {TEXT("Vitals_OneRow"), VitalsId}, {TEXT("Vitals_OneColumn"), VitalsId},
		{TEXT("Vitals_Horizontal_Buttons"), VitalsId}, {TEXT("Vitals_OneRow_Buttons"), VitalsId}, {TEXT("Vitals_Vertical_Buttons"), VitalsId},
		{TEXT("Vitals_OneColumn_Buttons"), VitalsId}, {TEXT("StatusBar_Usual"), StatusId},
		{TEXT("StatusBar_Warnings"), StatusId}, {TEXT("StatusBar_Alarm"), StatusId}, {TEXT("Effects_NoSelection"), EffectsId}, {TEXT("Effects_Selected"), EffectsId},
		{TEXT("LinkStatus"), LinkId}};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1000.f, Step), Css(1000.f, Step));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		const int32 M = Css(24.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		for (const FShot& Shot : Shots)
		{
			const bool bWhole = PersonalUIWholePicture::At(Step);
			const FRef Ref = LoadRef(Rects, Step, Shot.Name);
			FPicture Reference;
			if (!bWhole && (!Ref.bValid || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Shot.Name), Reference)))
			{
				AddError(At + TEXT(": no reference for ") + Shot.Name);
				continue;
			}
			// The reference's state.
			PersonalUIWindows::CloseAll();
			CloseEffects(TEXT("test"));
			const FString Name = Shot.Name;
			D.Options = FPersonalUIDeskOptions();
			const EVitalsForm ShotForm = Name.Contains(TEXT("OneRow")) ? EVitalsForm::HorizontalRow : Name.Contains(TEXT("OneColumn")) ? EVitalsForm::VerticalColumn
				: Name.Contains(TEXT("Vertical")) ? EVitalsForm::VerticalStacked : EVitalsForm::HorizontalStacked;
			FVitals V;
			V.bValid = true;
			V.Health = {689, 689};
			V.Stamina = {607, 843};
			V.Mana = {349, 776};
			SetVitalsForTests(V);
			SetShowNumbersForTests(true);
			FIndicators I;
			if (Name == TEXT("StatusBar_Usual"))
			{
				I.bBeneficial = true;
			}
			else if (Name == TEXT("StatusBar_Warnings"))
			{
				I.Link = EBand::Yellow; I.bBeneficial = true; I.bHarmful = true; I.bVitae = true; I.Burden = EBand::Yellow;
			}
			else if (Name == TEXT("StatusBar_Alarm"))
			{
				I.Link = EBand::Red; I.bHarmful = true; I.bVitae = true; I.Burden = EBand::Red; I.bChess = true;
			}
			SetIndicatorsForTests(I);
			FACELinkStatus Link;
			Link.bConnected = true;
			Link.bHasPing = true;
			Link.RoundTripSeconds = 0.093f;
			SetLinkStatusForTests(Link);
			SetRefSpells(Now);
			SelectSpell(0, TEXT("test"));
			for (const TCHAR* Id : WindowIds())
			{
				D.SetSaved(Id, nullptr);
			}
			if (Shot.Window == VitalsId || Shot.Window == StatusId)
			{
				SetVitalsForm(ShotForm, TEXT("test"));
				OpenPiecesForTests();
				D.Options.bQuickShow = Name.EndsWith(TEXT("_Buttons"));
			}
			else if (Shot.Window == EffectsId)
			{
				// The window as the indicator opens it, then its content with the reference's clock and the reference's handle.
				ToggleEffects(EEffects::Beneficial, TEXT("test"));
				PersonalUIWindows::Open(*D.FindSpec(EffectsId), SNew(SPersonalUIEffects).List(EEffects::Beneficial).Now(Now).ForceThumbCss(FVector2D(6.0, 150.0)));
				if (Name == TEXT("Effects_Selected"))
				{
					SelectSpell(1011, TEXT("test"));
				}
			}
			else
			{
				ToggleLink(TEXT("test"));
			}
			D.MoveTo(Shot.Window, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const FIntRect WindowRect = D.Rect(Shot.Window);
			const FIntPoint Origin = WindowRect.Min - FIntPoint(M, M);
			// The thin border's rounded corners, on the vitals' four forms at every step.
			if (Name.StartsWith(TEXT("Vitals_")) && !Name.EndsWith(TEXT("_Buttons")))
			{
				TArray<FString> CornerLines;
				// Interface Scale fixes: the dark edge is the window's outermost pixel, as every other window's.
				const bool bCorners = PersonalUICornerCheck::AllCorners(Picture, WindowRect, CornerLines);
				for (const FString& Line : CornerLines)
				{
					AddInfo(At + TEXT(": vitals corner ") + Line);
				}
				TestTrue(At + TEXT(": the vitals' four corners are the plan's 2 px rounding"), bCorners);
			}
			if (Name == TEXT("LinkStatus"))
			{
				// The line over Packet Loss as high as its art (at 1 or 3 px its two halves took different rows of it). Too small for the pictures' limits.
				const TSharedPtr<SPersonalUILinkStatus> LinkStatus = SPersonalUILinkStatus::FindIn(PersonalUIWindows::Find(LinkId)->GetContent());
				if (TestTrue(At + TEXT(": the link status window"), LinkStatus.IsValid() && LinkStatus->GetPiece(TEXT("rule")).IsValid()))
				{
					TestEqual(At + TEXT(": the line over Packet Loss is 2 css px high"), RectOf(LinkStatus->GetPiece(TEXT("rule"))).Height(), Css(2.f, Step));
				}
			}
			if (bWhole)
			{
				// Interface Scale fixes: no palette rectangles at this step: the whole picture against its reference.
				const FPicture Whole = Crop(Picture, FIntRect(Origin, WindowRect.Max + FIntPoint(M, M)));
				const FString WholeBase = Out / FString::Printf(TEXT("%d/%s"), Step, Shot.Name);
				SavePng(WholeBase + TEXT(".png"), Whole);
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Whole, WholeBase);
				continue;
			}
			// The Effects pictures are compared whole at 100% too, so the picture is the window's, not the reference's size.
			const bool bCompareWhole = PersonalUIWholePicture::Compared(Step) || Shot.Window == EffectsId;
			const FPicture Client = Crop(Picture, bCompareWhole ? FIntRect(Origin, WindowRect.Max + FIntPoint(M, M)) : FIntRect(Origin, Origin + FIntPoint(Reference.W, Reference.H)));
			// The same without the vitals' numbers (their ink is what changes between the two).
			FPicture NoText;
			if (Shot.Window == VitalsId)
			{
				SetShowNumbersForTests(false);
				Render(Root, Screen);
				NoText = Crop(Render(Root, Screen), FIntRect(Origin, Origin + FIntPoint(Reference.W, Reference.H)));
				SetShowNumbersForTests(true);
			}
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Shot.Name);
			SavePng(Base + TEXT(".png"), Client);
			if (bCompareWhole)
			{
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Base);
			}
			SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
			auto Local = [&Origin](const FIntRect& R) { return FIntRect(R.Min - Origin, R.Max - Origin); };
			double Worst = 0.0;
			FString WorstPiece;
			auto Check = [&](const FString& Piece, const FIntRect& C, double X, double Y, double W, double H)
			{
				const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - X), FMath::Abs(C.Min.Y - Y)), FMath::Max(FMath::Abs(C.Width() - W), FMath::Abs(C.Height() - H)));
				if (Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Piece;
				}
				const FString Text = FString::Printf(TEXT("%s: %s %s within 2 px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, Shot.Name, *Piece,
					C.Min.X, C.Min.Y, C.Width(), C.Height(), X, Y, W, H);
				TestTrue(Text, Largest <= 2.0);
			};
			// Long check fixes: the Effects window is the examine window's width, 20 css px wider than the reference (348 to 368);
			// its list, rows and description box grow with it, and its pixels differ from the reference (the picture is taken again).
			const double Wider = Shot.Window == EffectsId ? double(PersonalUISizes::CssPx(PersonalUIHud::EffectsInsideWidthCss - 340.f, Step)) : 0.0;
			Check(TEXT("window"), Local(WindowRect), Ref.WX, Ref.WY, Ref.WW + Wider, Ref.WH);
			TArray<FIntRect> Skip;
			for (const FRefPart& P : Ref.Parts)
			{
				// Text (another font engine) and spell icons (the client's icons from the DAT; the reference's are the palette's).
				if (!P.Text.IsEmpty() || P.Cls.StartsWith(TEXT("g-spell")))
				{
					Skip.Add(P.Px(2));
				}
				// The link status dots' words (text the reference's rects do not list): right of each dot, the line's height.
				if (P.Cls == TEXT("ac-dot"))
				{
					Skip.Add(FIntRect(FMath::FloorToInt(P.X + P.W) + Css(4.f, Step), FMath::FloorToInt(P.Y) - Css(8.f, Step), FMath::CeilToInt(P.X) + Css(300.f, Step), FMath::CeilToInt(P.Y + P.H) + Css(8.f, Step)));
				}
			}
			if (Shot.Window == VitalsId)
			{
				const TSharedPtr<SPersonalUIVitals> W = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
				const TArray<FRefPart> Meters = Ref.Find(TEXT("ac-meter ac-meter--vital"));
				const bool bVertical = IsVerticalForm(ShotForm);
				for (int32 N = 0; N < 3 && W && Meters.IsValidIndex(N); ++N)
				{
					// The body is drawn in the horizontal form (turned for the vertical one: its width is the window's height).
					const FIntPoint BodySize = bVertical ? FIntPoint(WindowRect.Height(), WindowRect.Width()) : FIntPoint(WindowRect.Width(), WindowRect.Height());
					const FIntRect Vial = SPersonalUIVitalsBody::VialRectPx(N, BodySize, Step, !IsStackedForm(ShotForm));
					// The vial's rect in the window (turned in the vertical form: its left end at the bottom, health at the left).
					const FIntRect InWindow = bVertical ? FIntRect(Vial.Min.Y, WindowRect.Height() - Vial.Max.X, Vial.Max.Y, WindowRect.Height() - Vial.Min.X)
						: Vial;
					const FIntRect C(InWindow.Min + WindowRect.Min - Origin, InWindow.Max + WindowRect.Min - Origin);
					Check(FString::Printf(TEXT("vial %d"), N), C, Meters[N].X, Meters[N].Y, Meters[N].W, Meters[N].H);
					// The text centered on the vial: the ink's middle on the vial's middle, within a pixel each way. After-merge build 2: not with
					// the buttons shown, which cover part of a vial's text (the same form without them is checked).
					if (Name.EndsWith(TEXT("_Buttons")))
					{
						continue;
					}
					const FInk Ink = MeasureTextInk(Client, NoText, C);
					if (TestTrue(At + TEXT(": ") + Shot.Name + FString::Printf(TEXT(": text on vial %d"), N), Ink.bAny))
					{
						const FVector2D VialMid = FVector2D(C.Min + C.Max) / 2.0;
						const FString Text = FString::Printf(TEXT("%s: %s: text on vial %d centered (ink middle %.2f,%.2f; vial middle %.1f,%.1f)"), *At, Shot.Name, N,
							Ink.MidX, Ink.MidY, VialMid.X, VialMid.Y);
						// Within a pixel each way, give or take the measure (whole pixels: an odd ink on an even box is half a pixel off).
						TestTrue(Text, FMath::Abs(Ink.MidX - VialMid.X) <= 1.25 && FMath::Abs(Ink.MidY - VialMid.Y) <= 1.25);
						Summary.Add(Text);
					}
				}
			}
			else if (Shot.Window == StatusId)
			{
				const TSharedPtr<SPersonalUIStatusBar> Bar = SPersonalUIStatusBar::FindIn(PersonalUIWindows::Find(StatusId)->GetContent());
				const TArray<FRefPart> Buttons = Ref.Find(TEXT("ac-status__btn"));
				for (int32 N = 0; N < NumIndicators && Bar && Buttons.IsValidIndex(N); ++N)
				{
					Check(FString::Printf(TEXT("button %d"), N), Local(RectOf(Bar->GetButton(EIndicator(N)))), Buttons[N].X, Buttons[N].Y, Buttons[N].W, Buttons[N].H);
				}
			}
			else if (Shot.Window == EffectsId)
			{
				const TSharedPtr<SPersonalUIEffects> E = SPersonalUIEffects::FindIn(PersonalUIWindows::Find(EffectsId)->GetContent());
				const TArray<FRefPart> Rows = Ref.Parts.FilterByPredicate([](const FRefPart& P) { return P.Cls == TEXT("ac-row"); });
				for (int32 N = 0; E && N < Rows.Num(); ++N)
				{
					Check(FString::Printf(TEXT("row %d"), N), Local(RectOf(E->GetRow(N))), Rows[N].X, Rows[N].Y, Rows[N].W + Wider, Rows[N].H);
				}
				const TArray<FRefPart> Box = Ref.Find(TEXT("ac-scrollbox"));
				if (E && Box.Num())
				{
					// Long check fixes (item 22): the line 16 css px higher (as far from the bottom frame as the examine window's), the
					// list 16 shorter than the reference's.
					Check(TEXT("list box"), Local(RectOf(E->GetScrollBox())), Box[0].X, Box[0].Y, Box[0].W + Wider, Box[0].H - PersonalUISizes::CssPx(16.f, Step));
				}
				const TArray<FRefPart> Hint = Ref.Find(TEXT("ac-muted"));
				if (E && Hint.Num() && E->GetHintBox())
				{
					// The hint's line box (its text's box in the reference is the text's own width, centered).
					const FIntRect H = Local(RectOf(E->GetHintBox()));
					// Item 22: the description's box starts 16 css px higher, so its middle is 8 higher than the reference's.
					TestTrue(At + TEXT(": Select a Spell centered on the reference's line, 8 css px higher"), FMath::Abs((H.Min.Y + H.Max.Y) / 2.0 - (Hint[0].Y + Hint[0].H / 2.0 - 8.0 * Step / 100.0)) <= 2.0);
				}
			}
			const FCompare Cmp = ComparePixels(Client, Reference, Skip);
			Summary.Add(FString::Printf(TEXT("%s | %d | %.2f (%s) | %.2f, %.2f%% | %dx%d, %dx%d"), Shot.Name, Step, Worst, *WorstPiece, Cmp.Mean, Cmp.Share * 100.0, Client.W, Client.H, Reference.W, Reference.H));
			AddInfo(Summary.Last());
			TestTrue(FString::Printf(TEXT("%s: %s: pixels match the reference (mean %.2f, share > 24 %.2f%%)"), *At, Shot.Name, Cmp.Mean, Cmp.Share * 100.0), Cmp.Mean <= 1.5 && Cmp.Share <= 0.01);
		}

		// HUD sizes (2026-11-29): each of the seven heights at three lengths (160, 380, 600), full: every vial drawn from its own picture
		// (vital_<kind>_full_<h>), its left part and its last 12 css px with nothing stretched, no gap and no overlap (every drawn column of
		// each vial's middle row is the picture's own column, over the black ground); the right end's crop saved enlarged. Then at each height
		// the numbers centered on each vial by their ink (Ink against the vial's middle, the numbers' render less the one without them).
		{
			FVitals Full;
			Full.bValid = true;
			Full.Health = {100, 100};
			Full.Stamina = {100, 100};
			Full.Mana = {100, 100};
			D.Options = FPersonalUIDeskOptions();
			SetVitalsForm(EVitalsForm::HorizontalStacked, TEXT("test"));
			PersonalUIWindows::CloseAll();
			for (const TCHAR* Id : WindowIds())
			{
				D.SetSaved(Id, nullptr);
			}
			OpenPiecesForTests();
			static const TCHAR* Kinds[3] = {TEXT("health"), TEXT("stamina"), TEXT("mana")};
			for (int32 H = MinVialCss; H <= MaxVialCss; H += 2)
			{
				FPicture Tex[3];
				bool bTex = true;
				for (int32 K = 0; K < 3; ++K)
				{
					bTex &= LoadPng(PersonalUITestTextures::Png(FString::Printf(TEXT("vital_%s_full_%d"), Kinds[K], H), Step), Tex[K]);
				}
				TestTrue(At + FString::Printf(TEXT(": the vial pictures for %d"), H), bTex);
				SetVitalsForTests(Full);
				SetShowNumbersForTests(false);
				for (const float L : {160.f, 380.f, 600.f})
				{
					SetVitalsSize(L, H);
					OpenPiecesForTests();
					D.MoveTo(VitalsId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
					Render(Root, Screen);
					const FPicture P = Render(Root, Screen);
					const FIntRect W = D.Rect(VitalsId);
					int32 Worst = 0, WorstAt = -1, WorstVial = -1;
					for (int32 K = 0; K < 3 && bTex; ++K)
					{
						const FIntRect Vial = SPersonalUIVitalsBody::VialRectPx(K, W.Size(), Step);
						TestEqual(At + FString::Printf(TEXT(": vials %d, vial %d as high as its picture"), H, K), Vial.Height(), Tex[K].H);
						const int32 Row = Vial.Height() / 2;
						const int32 Y = W.Min.Y + Vial.Min.Y + Row;
						const int32 X0 = W.Min.X + Vial.Min.X, X1 = W.Min.X + Vial.Max.X;
						const int32 Len = X1 - X0, E = Css(VialEndCss, Step);
						for (int32 X = 0; X < Len; ++X)
						{
							const int32 Src = X < Len - E ? X : Tex[K].W - (Len - X);
							const FColor T = Tex[K].At(Src, Row), D2 = P.At(X0 + X, Y);
							auto Over = [&T](uint8 C) { return int32(FMath::RoundToInt(float(C) * float(T.A) / 255.f)); };
							const int32 Diff = FMath::Max3(FMath::Abs(Over(T.R) - D2.R), FMath::Abs(Over(T.G) - D2.G), FMath::Abs(Over(T.B) - D2.B));
							if (Diff > Worst)
							{
								Worst = Diff;
								WorstAt = X;
								WorstVial = K;
							}
						}
					}
					const FIntRect Vial0 = SPersonalUIVitalsBody::VialRectPx(0, W.Size(), Step);
					const int32 Len = Vial0.Width(), E = Css(VialEndCss, Step);
					const FString Text = FString::Printf(TEXT("%s: vials %d, length %.0f: each vial drawn from its own picture's columns 0..%d and its last %d (largest difference %d, vial %d column %d)"),
						*At, H, L, Len - E - 1, E, Worst, WorstVial, WorstAt);
					TestTrue(Text, bTex && Worst <= 6);
					AddInfo(Text);
					Summary.Add(Text);
					if (L == 600.f)
					{
						const int32 X1 = W.Min.X + Vial0.Max.X;
						const FPicture End = Crop(P, FIntRect(X1 - Css(40.f, Step), W.Min.Y, W.Max.X + Css(4.f, Step), W.Max.Y));
						FPicture Big;
						Big.W = End.W * 8;
						Big.H = End.H * 8;
						Big.Pixels.SetNum(Big.W * Big.H);
						for (int32 BY = 0; BY < Big.H; ++BY) for (int32 BX = 0; BX < Big.W; ++BX) Big.Pixels[BY * Big.W + BX] = End.At(BX / 8, BY / 8);
						SavePng(Out / FString::Printf(TEXT("%d/Vial_end_%d_x8.png"), Step, H), Big);
					}
				}
				// The numbers at this height (the reference's values), at 210: centered on each vial by their ink, both ways.
				FVitals V;
				V.bValid = true;
				V.Health = {689, 689};
				V.Stamina = {607, 843};
				V.Mana = {349, 776};
				SetVitalsForTests(V);
				SetVitalsSize(DefaultLengthCss, H);
				OpenPiecesForTests();
				D.MoveTo(VitalsId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
				SetShowNumbersForTests(true);
				Render(Root, Screen);
				const FPicture With = Render(Root, Screen);
				SetShowNumbersForTests(false);
				Render(Root, Screen);
				const FPicture Without = Render(Root, Screen);
				const FIntRect W = D.Rect(VitalsId);
				const TSharedPtr<SPersonalUIVitals> Widget = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
				TestTrue(At + FString::Printf(TEXT(": vials %d: the text %.0f px"), H, TextCssFor(H)), Widget && Widget->GetBody()->GetText(0)->GetFont().Size == SPersonalUIVitalsBody::TextFont(H).Size);
				for (int32 K = 0; K < 3; ++K)
				{
					const FIntRect Vial = SPersonalUIVitalsBody::VialRectPx(K, W.Size(), Step);
					const FIntRect C(W.Min + Vial.Min, W.Min + Vial.Max);
					const FInk Ink = MeasureTextInk(With, Without, C);
					if (TestTrue(At + FString::Printf(TEXT(": vials %d: text on vial %d"), H, K), Ink.bAny))
					{
						const FVector2D VialMid = FVector2D(C.Min + C.Max) / 2.0;
						const FString Text = FString::Printf(TEXT("%s: vials %d: text on vial %d centered by its ink (ink middle %.2f,%.2f; vial middle %.1f,%.1f)"), *At, H, K,
							Ink.MidX, Ink.MidY, VialMid.X, VialMid.Y);
						TestTrue(Text, FMath::Abs(Ink.MidX - VialMid.X) <= 1.25 && FMath::Abs(Ink.MidY - VialMid.Y) <= 1.25);
						Summary.Add(Text);
					}
				}
			}
			SetVitalsSize(DefaultLengthCss, DefaultVialCss);
		}

		// After-merge build 2: the vials longer than their 600 css px pictures (601, 900, 1200), full, stacked, at each of the seven heights:
		// every drawn column is the picture's column the parts name (nothing stretched), and through the repeated middle every column
		// matches the one a period before it, so no seam or step shows where the middle repeats. Saved: the whole window at 17, and the
		// first join (where the middle starts again) enlarged 6 times, Saved/Automation/PersonalUI/Hud/<step>/Vial_long_<length>.png.
		{
			FVitals Full;
			Full.bValid = true;
			Full.Health = {100, 100};
			Full.Stamina = {100, 100};
			Full.Mana = {100, 100};
			const FIntPoint Long(Css(1400.f, Step), Css(300.f, Step));
			D.SetScreen(Long, Step);
			SetVitalsForTests(Full);
			SetShowNumbersForTests(false);
			SetVitalsForm(EVitalsForm::HorizontalStacked, TEXT("test"));
			static const TCHAR* Kinds[3] = {TEXT("health"), TEXT("stamina"), TEXT("mana")};
			for (int32 H = MinVialCss; H <= MaxVialCss; H += 2)
			{
				FPicture Tex[3];
				bool bTex = true;
				for (int32 K = 0; K < 3; ++K)
				{
					bTex &= LoadPng(PersonalUITestTextures::Png(FString::Printf(TEXT("vital_%s_full_%d"), Kinds[K], H), Step), Tex[K]);
				}
				for (const float L : {601.f, 900.f, 1200.f})
				{
					SetVitalsSize(L, H);
					OpenPiecesForTests();
					D.MoveTo(VitalsId, FIntPoint(Css(50.f, Step), Css(50.f, Step)));
					Render(Root, Long);
					const FPicture P = Render(Root, Long);
					const FIntRect W = D.Rect(VitalsId);
					int32 WorstMap = 0, WorstSeam = 0, SeamAt = -1, SeamVial = -1;
					const int32 E = Css(VialEndCss, Step);
					for (int32 K = 0; K < 3 && bTex; ++K)
					{
						const FIntRect Vial = SPersonalUIVitalsBody::VialRectPx(K, W.Size(), Step);
						const int32 X0 = W.Min.X + Vial.Min.X, Len = Vial.Width();
						const TArray<FVialPart> Parts = VialParts(Len, Tex[K].W, E, Step);
						const FIntRect Repeat = VialRepeatPx(Tex[K].W, Step);
						const int32 Period = Repeat.Min.Y;
						for (const int32 Row : {Vial.Height() / 4, Vial.Height() / 2, Vial.Height() * 3 / 4})
						{
							const int32 Y = W.Min.Y + Vial.Min.Y + Row;
							for (const FVialPart& Part : Parts)
							{
								for (int32 X = Part.Dst; X < Part.Dst + Part.W; ++X)
								{
									const FColor T = Tex[K].At(Part.Src + (X - Part.Dst), Row), D2 = P.At(X0 + X, Y);
									auto Over = [&T](uint8 C) { return int32(FMath::RoundToInt(float(C) * float(T.A) / 255.f)); };
									WorstMap = FMath::Max(WorstMap, FMath::Max3(FMath::Abs(Over(T.R) - D2.R), FMath::Abs(Over(T.G) - D2.G), FMath::Abs(Over(T.B) - D2.B)));
								}
							}
							// The repeated middle: from one period past its start to the end part, each column as the one a period before.
							for (int32 X = Repeat.Min.X + Period; X < Len - E; ++X)
							{
								const FColor A = P.At(X0 + X, Y), B = P.At(X0 + X - Period, Y);
								const int32 Diff = FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B));
								if (Diff > WorstSeam)
								{
									WorstSeam = Diff;
									SeamAt = X;
									SeamVial = K;
								}
							}
						}
					}
					const FString Text = FString::Printf(TEXT("%s: vials %d, length %.0f: drawn from the picture's columns (largest difference %d); the repeated middle without a seam (largest difference to the column a period before %d, vial %d column %d)"),
						*At, H, L, WorstMap, WorstSeam, SeamVial, SeamAt);
					TestTrue(Text, bTex && WorstMap <= 6 && WorstSeam <= 6);
					AddInfo(Text);
					Summary.Add(Text);
					if (H == DefaultVialCss)
					{
						SavePng(Out / FString::Printf(TEXT("%d/Vial_long_%.0f.png"), Step, L), Crop(P, FIntRect(W.Min - FIntPoint(Css(8.f, Step), Css(8.f, Step)), W.Max + FIntPoint(Css(8.f, Step), Css(8.f, Step)))));
						const FIntRect Vial = SPersonalUIVitalsBody::VialRectPx(0, W.Size(), Step);
						const int32 Join = W.Min.X + Vial.Min.X + VialRepeatPx(Css(VialPictureCss, Step), Step).Max.X;
						const FPicture Near = Crop(P, FIntRect(Join - Css(40.f, Step), W.Min.Y, Join + Css(40.f, Step), W.Max.Y));
						FPicture Big;
						Big.W = Near.W * 6;
						Big.H = Near.H * 6;
						Big.Pixels.SetNum(Big.W * Big.H);
						for (int32 BY = 0; BY < Big.H; ++BY) for (int32 BX = 0; BX < Big.W; ++BX) Big.Pixels[BY * Big.W + BX] = Near.At(BX / 6, BY / 6);
						SavePng(Out / FString::Printf(TEXT("%d/Vial_long_%.0f_join_x6.png"), Step, L), Big);
					}
				}
			}
			SetVitalsSize(DefaultLengthCss, DefaultVialCss);
			D.SetScreen(Screen, Step);
		}

		// The world tooltip: the one-line tooltip at the one tooltip place from the pointer.
		{
			const FRef Ref = LoadRef(Rects, Step, TEXT("Tooltip_World"));
			FPicture Reference;
			const bool bWhole = PersonalUIWholePicture::At(Step);
			if (bWhole)
			{
				// Interface Scale fixes: no palette rectangles at this step: the whole picture against its reference.
				const FIntPoint Size = PersonalUIWholePicture::SizeFrom100(ThemeDir(), TEXT("Tooltip_World"), Step);
				Reference.W = Size.X;
				Reference.H = Size.Y;
			}
			if (bWhole ? Reference.W > 0 : Ref.bValid && LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/Tooltip_World.png"), Step), Reference))
			{
				const FVector2D Pointer = FVector2D(double(M), double(M)) - PersonalUITipPlace::OffsetPx(Step);
				TSharedPtr<SPersonalUIWorldTip> Tip;
				const TSharedRef<SWidget> TipRoot = SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
					+ SOverlay::Slot()[SAssignNew(Tip, SPersonalUIWorldTip).Name(TEXT("The Marketplace of Dereth")).Pointer(Pointer)];
				Tip->Tick(FGeometry(), 0.0, 0.f);
				Render(TipRoot, FIntPoint(Reference.W, Reference.H));
				const FPicture Client = Render(TipRoot, FIntPoint(Reference.W, Reference.H));
				SavePng(Out / FString::Printf(TEXT("%d/Tooltip_World.png"), Step), Client);
				if (PersonalUIWholePicture::Compared(Step))
				{
					PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, TEXT("Tooltip_World"), Client, Out / FString::Printf(TEXT("%d/Tooltip_World"), Step));
				}
				if (!bWhole)
				{
				SavePng(Out / FString::Printf(TEXT("%d/Tooltip_World_pair.png"), Step), Pair(Reference, Client));
				const FIntRect C = RectOf(Tip->GetTip());
				const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - Ref.WX), FMath::Abs(C.Min.Y - Ref.WY)), FMath::Abs(C.Height() - Ref.WH));
				const FString Text = FString::Printf(TEXT("%s: Tooltip_World at the pointer + 14, 22 (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, C.Min.X, C.Min.Y, C.Width(), C.Height(), Ref.WX, Ref.WY, Ref.WW, Ref.WH);
				TestTrue(Text, Largest <= 2.0);
				AddInfo(Text);
				TArray<FIntRect> Skip;
				for (const FRefPart& P : Ref.Parts)
				{
					if (!P.Text.IsEmpty())
					{
						Skip.Add(P.Px(2));
					}
				}
				// The plate is as wide as its text (another font engine): its right end is left out too.
				Skip.Add(FIntRect(FMath::Min(C.Max.X, FMath::FloorToInt(Ref.WX + Ref.WW)) - Css(14.f, Step), 0, Reference.W, Reference.H));
				const FCompare Cmp = ComparePixels(Client, Reference, Skip);
				Summary.Add(FString::Printf(TEXT("Tooltip_World | %d | %.2f | %.2f, %.2f%% | %dx%d"), Step, Largest, Cmp.Mean, Cmp.Share * 100.0, Reference.W, Reference.H));
				TestTrue(FString::Printf(TEXT("%s: Tooltip_World: pixels (mean %.2f, share > 24 %.2f%%)"), *At, Cmp.Mean, Cmp.Share * 100.0), Cmp.Mean <= 1.5 && Cmp.Share <= 0.01);
				}
			}
		}

		// The notices: the reference's two lines' places (its picture shows no line: the rects only), the fading line at 55%.
		{
			const FRef Ref = LoadRef(Rects, Step, TEXT("Notice"));
			const TArray<FRefPart> Lines = Ref.Find(TEXT("ac-notice"));
			if (Lines.Num() == 2)
			{
				TArray<FNoticeShown> Shown = {{Lines[0].Text, 0.55f}, {Lines[1].Text, 1.f}};
				TSharedPtr<SPersonalUINotices> W;
				const FIntPoint Size(Css(1100.f, Step), Css(120.f, Step));
				const TSharedRef<SWidget> NoticeRoot = SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
					+ SOverlay::Slot()[SAssignNew(W, SPersonalUINotices).Lines(Shown).VitalsPx(FIntRect())];
				Render(NoticeRoot, Size);
				const FPicture Client = Render(NoticeRoot, Size);
				SavePng(Out / FString::Printf(TEXT("%d/Notice.png"), Step), Client);
				for (int32 N = 0; N < 2 && W->GetLineRects().IsValidIndex(N); ++N)
				{
					const FIntRect R = W->GetLineRects()[N];
					const FString Text = FString::Printf(TEXT("%s: notice line %d at %d, %d high (reference %.0f, %.0f)"), *At, N, R.Min.Y, R.Height(), Lines[N].Y, Lines[N].H);
					AddInfo(Text);
					TestTrue(Text, FMath::Abs(R.Min.Y - Lines[N].Y) <= 2.0 && FMath::Abs(R.Height() - Lines[N].H) <= 2.0);
					// The yellow text's ink (red and green high).
					int32 MinX = MAX_int32, MaxX = MIN_int32;
					for (int32 Y = R.Min.Y; Y < R.Max.Y; ++Y)
					{
						for (int32 X = 0; X < Client.W; ++X)
						{
							const FColor Px = Client.At(X, Y);
							if (Px.R > 120 && Px.G > 110)
							{
								MinX = FMath::Min(MinX, X);
								MaxX = FMath::Max(MaxX, X + 1);
							}
						}
					}
					TestTrue(FString::Printf(TEXT("%s: notice line %d drawn, centered across (ink %d-%d)"), *At, N, MinX, MaxX),
						MaxX > MinX && FMath::Abs((MinX + MaxX) / 2.0 - Size.X / 2.0) <= 3.0);
				}
			}
		}
	}
	FFileHelper::SaveStringToFile(FString::Join(Summary, TEXT("\n")), *(Out / TEXT("Summary.txt")));
	return true;
}

// Side item 1: the Keybinds key name centered in its red button both ways, at every step (its ink against the button's inside).
// Side items 2 and 4 are in ACE.Personal.UI.Keybinds.Rows.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudKeybindsCellsTest, "ACE.Personal.UI.Keybinds.Cells",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudKeybindsCellsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	TestTrue(TEXT("Middle Mouse Button shortens to Middle Mouse first"), PersonalUIKeybinds::ShortForms(TEXT("Middle Mouse Button")).IsValidIndex(1)
		&& PersonalUIKeybinds::ShortForms(TEXT("Middle Mouse Button"))[1] == TEXT("Middle Mouse"));
	TestEqual(TEXT("a short name has one form"), PersonalUIKeybinds::ShortForms(TEXT("B")).Num(), 1);
	if (!FSlateApplication::IsInitialized())
	{
		return true;
	}
	const FString PreviousIni = GGameUserSettingsIni;
	FConfigFile File;
	File.NoSave = true;
	GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIKeybindsCells.ini");
	GConfig->SetFile(GGameUserSettingsIni, &File);
	ACEInputBindings::Reload();
	FPersonalUIStyle::SetDataDirForTests(FString());
	ON_SCOPE_EXIT
	{
		PersonalUIKeybinds::CancelCapture();
		PersonalUIKeybinds::SelectCommand(FKey());
		PersonalUIScale::SetTestStep(0);
		GGameUserSettingsIni = PreviousIni;
		ACEInputBindings::Reload();
	};
	auto Key = [](const TCHAR* Label)
	{
		const PersonalUIKeybinds::FCommand* C = PersonalUIKeybinds::Commands().FindByPredicate([Label](const PersonalUIKeybinds::FCommand& X) { return X.Label == Label; });
		return C ? C->Key : FKey();
	};
	// 2026-11-30 (gvbz, audit): of the sections only Backpack has a command (with default keys); three page commands get keys here so
	// there are cells with names to measure.
	const FKey Community = Key(TEXT("Community: Fellowship")), Backpack = Key(TEXT("Backpack")), Spells = Key(TEXT("Spells: Spellbook"));
	const FKey Character = Key(TEXT("Character: Skills"));
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): the measure skipped."));
		return true;
	}
	PersonalUIKeybinds::FKeySet WithKeys = PersonalUIKeybinds::DefaultSet();
	auto PutKey = [&WithKeys](FKey Command, int32 Slot, FKey Chord)
	{
		TArray<PersonalNewInterfaceKeys::FKeySet::FSlot>& Slots = WithKeys.Bindings.FindOrAdd(Command);
		Slots.SetNum(ACEInputBindings::BindingSlots);
		Slots[Slot].Chord = FInputChord(Chord);
	};
	PutKey(Community, 0, EKeys::F3);
	PutKey(Spells, 0, EKeys::F5);
	PutKey(Spells, 1, EKeys::F6);
	PutKey(Character, 0, EKeys::F8);
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUIKeybinds::SetDraftForTests(WithKeys);
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Keybinds);
		// The first Keybinds page takes the keys in effect as its draft: the keys to measure are set again once the page is there.
		PersonalUIKeybinds::SetDraftForTests(WithKeys);
		const FIntPoint Size = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Settings")), Step);
		const TSharedRef<SWidget> Root = SNew(SPersonalUIScaler)[Page];
		// Side item 1: each cell with a name, its ink centered on the button's inside (within a pixel each way). The ink is what changes
		// between the page with the default keys and the same page with no keys.
		Render(Root, Size);
		const FPicture P = Render(Root, Size);
		PersonalUIKeybinds::SetDraftForTests(PersonalUIKeybinds::FKeySet());
		Render(Root, Size);
		const FPicture Empty = Render(Root, Size);
		PersonalUIKeybinds::SetDraftForTests(WithKeys);
		int32 Measured = 0;
		for (const TPair<FKey, int32>& C : TArray<TPair<FKey, int32>>{{Backpack, 0}, {Backpack, 1}, {Community, 0}, {Spells, 0}, {Spells, 1}, {Character, 0}})
		{
			const TSharedPtr<SPersonalUIKeyCell> W = Page->GetKeyCell(C.Key, C.Value);
			if (!W || W->GetShownText().IsEmpty())
			{
				continue;
			}
			const FIntRect R = RectOf(W);
			const PersonalUIFrame::FSpan Inside = PersonalUIFrame::FramedInside(SPersonalUIButton::BrushName(EPersonalUIButtonColor::Red, true, EPersonalUIButtonState::Ready), Step, R.Height(), 24.f, 2.f);
			const FInk Ink = MeasureTextInk(P, Empty, R);
			if (!TestTrue(At + TEXT("ink in the cell ") + W->GetShownText(), Ink.bAny))
			{
				continue;
			}
			// Across: the ink's middle on the button's; down: on the inside's middle (capitals and digits). Within a pixel, give or take the measure.
			const double CellX = (R.Min.X + R.Max.X) / 2.0, InsideY = R.Min.Y + Inside.Middle();
			const FString Text = FString::Printf(TEXT("%scell '%s' centered (ink %.2f,%.2f; button %.2f,%.2f)"), *At, *W->GetShownText(), Ink.MidX, Ink.MidY, CellX, InsideY);
			TestTrue(Text, FMath::Abs(Ink.MidX - CellX) <= 1.25 && FMath::Abs(Ink.MidY - InsideY) <= 1.25);
			AddInfo(Text);
			++Measured;
		}
		TestTrue(At + TEXT("cells measured"), Measured >= 4);
	}
	return true;
}
// After-merge build 2 (gvbz, 2026-12-01): Vertical Vitals Bars left Config. The old option is read once, for a character with no saved
// form (on: vertical, stacked); then the saved form holds, the option is neither read nor written, and the form switches the window at once.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudVerticalSettingTest, "ACE.Personal.UI.Hud.VerticalSetting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudVerticalSettingTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudVerticalSetting"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	D.SetScreen(FIntPoint(1400, 900), 100);
	const TSharedRef<SPersonalUISettingsPage> G = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
	TestFalse(TEXT("no Vertical Vitals Bars on Config"), G->GetCheck(TEXT("Vertical Vitals Bars")).IsValid());
	// The old option on: a character with no saved form starts vertical, stacked.
	GConfig->SetBool(TEXT("Personal.UI"), VerticalKey, true, GGameUserSettingsIni);
	SetCharacterForTests(TEXT("test/vertical"));
	OpenPiecesForTests();
	TestEqual(TEXT("the old option on: vertical, stacked"), VitalsForm(), EVitalsForm::VerticalStacked);
	const TSharedPtr<SPersonalUIVitals> V = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
	TestTrue(TEXT("the vitals stand"), V && V->IsVertical() && D.Rect(VitalsId).Height() > D.Rect(VitalsId).Width());
	// The saved form holds: the option turned off changes nothing for this character.
	GConfig->SetBool(TEXT("Personal.UI"), VerticalKey, false, GGameUserSettingsIni);
	OpenPiecesForTests();
	TestEqual(TEXT("the option off afterwards: the saved form holds"), VitalsForm(), EVitalsForm::VerticalStacked);
	// A switch of the saved form: the window follows at once; the option is not written.
	SetVitalsForm(EVitalsForm::HorizontalStacked, TEXT("test"));
	const TSharedPtr<SPersonalUIVitals> H = SPersonalUIVitals::FindIn(PersonalUIWindows::Find(VitalsId)->GetContent());
	TestTrue(TEXT("the vitals lie again"), H && !H->IsVertical() && D.Rect(VitalsId).Width() > D.Rect(VitalsId).Height());
	GConfig->SetBool(TEXT("Personal.UI"), VerticalKey, true, GGameUserSettingsIni);
	SetVitalsForm(EVitalsForm::HorizontalRow, TEXT("test"));
	bool bOn = false;
	GConfig->GetBool(TEXT("Personal.UI"), VerticalKey, bOn, GGameUserSettingsIni);
	TestTrue(TEXT("the option neither written nor read for a character with a form"), bOn && VitalsForm() == EVitalsForm::HorizontalRow);
	// A new character with the option off: horizontal, stacked.
	GConfig->SetBool(TEXT("Personal.UI"), VerticalKey, false, GGameUserSettingsIni);
	SetCharacterForTests(TEXT("test/vertical2"));
	OpenPiecesForTests();
	TestEqual(TEXT("a new character, the option off: horizontal, stacked"), VitalsForm(), EVitalsForm::HorizontalStacked);
	return true;
}

// --- Stage F run 2: the combat bar and the jump meter ------------------------------------------------------------------------------

namespace PersonalUIHudTests
{
	constexpr int32 PeaceMode = 1, MeleeMode = 2, MissileMode = 4, MagicMode = 8;

	PersonalUIHudCombat::FCombatState CombatState(int32 Mode, float Mark = .5f)
	{
		PersonalUIHudCombat::FCombatState S;
		S.bValid = true;
		S.Mode = Mode;
		S.Mark = Mark;
		S.Height = PersonalUIHudCombat::Medium;
		S.bAutoRepeat = true;
		S.bAutoTarget = true;
		S.bViewCombat = false;
		return S;
	}

	bool Near(double A, double B, double Tol = 0.01)
	{
		return FMath::Abs(A - B) <= Tol;
	}

	/** What the session sent (the existing sink of PersonalCreatureWatch, on FACESession::SendGameAction's marked line). */
	struct FCombatSent
	{
		TArray<TPair<uint32, TArray<uint8>>> Sent;
		FCombatSent()
		{
			PersonalCreatureWatch::SetSentSinkForTests([this](uint32 Action, const TArray<uint8>& Payload) { Sent.Add({Action, Payload}); });
		}
		~FCombatSent()
		{
			PersonalCreatureWatch::SetSentSinkForTests(nullptr);
		}
		TArray<TPair<uint32, TArray<uint8>>> Of(uint32 Action) const
		{
			return Sent.FilterByPredicate([Action](const TPair<uint32, TArray<uint8>>& E) { return E.Key == Action; });
		}
	};

	/** An attack's guid, height and power as the server reads them (TargetedMeleeAttack and TargetedMissileAttack). */
	struct FAttack
	{
		uint32 Guid = 0;
		uint32 Height = 0;
		float Power = -1.f;
	};
	FAttack ReadAttack(const TArray<uint8>& Payload)
	{
		FAttack A;
		if (Payload.Num() >= 12)
		{
			FMemory::Memcpy(&A.Guid, Payload.GetData(), 4);
			FMemory::Memcpy(&A.Height, Payload.GetData() + 4, 4);
			FMemory::Memcpy(&A.Power, Payload.GetData() + 8, 4);
		}
		return A;
	}
}

// The combat bar's and the jump meter's rules: shown and hidden per mode and option, the charge maths as the binder's, the layout at
// its two widths, the bar composed from the picture's two parts.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudCombatRulesTest, "ACE.Personal.UI.Hud.CombatRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudCombatRulesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	namespace HC = PersonalUIHudCombat;
	// Shown as retail's window is: melee and missile, not Advanced; never in magic or peace. 2026-11-29 (gvbz): the Action Deck's "Hide native
	// melee / missile bar" no longer hides it.
	for (const int32 Mode : {PeaceMode, MeleeMode, MissileMode, MagicMode})
	{
		for (const bool bAdvanced : {false, true})
		{
			for (const bool bDeck : {false, true})
			{
				HC::FCombatState S = CombatState(Mode);
				S.bAdvanced = bAdvanced;
				S.bDeckHides = bDeck;
				const bool bWant = (Mode == MeleeMode || Mode == MissileMode) && !bAdvanced;
				TestEqual(FString::Printf(TEXT("mode %d, Advanced %d, deck %d: the combat bar"), Mode, bAdvanced, bDeck), HC::ShowsCombatBar(S), bWant);
				TestFalse(FString::Printf(TEXT("mode %d, Advanced %d: no jump meter at rest"), Mode, bAdvanced), HC::ShowsJumpMeter(S));
				S.bCharging = true;
				TestEqual(FString::Printf(TEXT("mode %d, Advanced %d, charging: the Advanced power bar"), Mode, bAdvanced), HC::ShowsJumpMeter(S),
					bAdvanced && (Mode == MeleeMode || Mode == MissileMode));
			}
		}
	}
	TestFalse(TEXT("an invalid state shows nothing"), HC::ShowsCombatBar(HC::FCombatState()));
	HC::FCombatState J = CombatState(PeaceMode);
	J.Jump = .4f;
	TestTrue(TEXT("jump held: the jump meter (any mode)"), HC::ShowsJumpMeter(J));
	TestTrue(TEXT("its fill is the jump's charge"), Near(HC::JumpMeterFill(J), .4));
	J.Jump = .005f;
	TestFalse(TEXT("under 0.01: none (retail's rule)"), HC::ShowsJumpMeter(J));
	HC::FCombatState A = CombatState(MeleeMode);
	A.bAdvanced = true;
	A.bRepeating = true;
	A.Charge = .7f;
	TestTrue(TEXT("Advanced, repeating: the power bar"), HC::ShowsJumpMeter(A) && Near(HC::JumpMeterFill(A), .7));
	// The bar's bright part: the mark at rest, the charge while it is drawn (charging, sent, repeating).
	HC::FCombatState B = CombatState(MeleeMode, .3f);
	B.Charge = .8f;
	TestTrue(TEXT("at rest: up to the mark"), Near(HC::BarValue(B), .3));
	B.bRequestSent = true;
	TestTrue(TEXT("sent: the charge"), Near(HC::BarValue(B), .8));
	TestEqual(TEXT("melee: Power"), FString(HC::EndWord(MeleeMode)), FString(TEXT("Power")));
	TestEqual(TEXT("missile: Accuracy"), FString(HC::EndWord(MissileMode)), FString(TEXT("Accuracy")));
	// The charge (the binder's GetCombatPowerChargeDuration and ReleaseCombatPowerCharge) and the keys' steps.
	TestTrue(TEXT("half a second: half"), Near(HC::ChargeAt(.5, false), .5));
	TestTrue(TEXT("full after a second, held longer stays full"), Near(HC::ChargeAt(1.0, false), 1.0) && Near(HC::ChargeAt(5.0, false), 1.0));
	TestTrue(TEXT("dual wield: full after 0.8 s"), Near(HC::ChargeAt(.4, true), .5) && Near(HC::ChargeAt(.8, true), 1.0));
	TestTrue(TEXT("release: at least the mark"), Near(HC::ReleasePower(.5f, .25f, false), .5) && Near(HC::ReleasePower(.2f, .9f, false), .9));
	TestTrue(TEXT("release, Advanced: the charge itself"), Near(HC::ReleasePower(.5f, .25f, true), .25));
	TestTrue(TEXT("key step up from the middle"), Near(HC::StepMark(.5f, 1), 4.0 / 6.0));
	TestTrue(TEXT("key step down, rounded to a sixth first"), Near(HC::StepMark(.55f, -1), 2.0 / 6.0));
	TestTrue(TEXT("steps stop at 0 and 1"), Near(HC::StepMark(0.f, -1), 0.0) && Near(HC::StepMark(1.f, 1), 1.0));
	// The layout at 560 (the reference's rects less its 24 px margin) and at 880.
	const float Power = HC::RightWordCss(MeleeMode), Accuracy = HC::RightWordCss(MissileMode);
	AddInfo(FString::Printf(TEXT("the right words' widths: Power %.2f, Accuracy %.2f css px (the reference's Accuracy box 67.66 = 51.66 + 16)"), Power, Accuracy));
	const HC::FLayout L = HC::Layout(560.f, Power);
	// 2026-11-29, 15 px text: the heights' column 98 (it was 100.34), so the main part is 462 and its bar 440.
	TestTrue(TEXT("560: the power bar 10,13 440x18"), Near(L.Bar.X, 10.0) && Near(L.Bar.Y, 13.0) && Near(L.Bar.W, 440.0) && Near(L.Bar.H, 18.0));
	// 2026-11-30 (gvbz, audit): the words a mark's width (14) in from the bar's ends, and the slider the whole bar.
	TestTrue(TEXT("560: Speed 56 wide, 14 in from the bar's left; Power 56 wide, 14 in from its right"), Near(L.LeftWord.X, 24.0) && Near(L.LeftWord.W, 56.0)
		&& Near(L.RightWord.X, 380.0) && Near(L.RightWord.W, 56.0));
	TestTrue(TEXT("560: the slider is the whole bar, 440"), Near(L.Slider.X, 10.0) && Near(L.Slider.W, 440.0));
	TestTrue(TEXT("560: the gems 28 by 28 at 10, 48, 86, 44 down"), Near(L.Gems[0].X, 10.0) && Near(L.Gems[1].X, 48.0) && Near(L.Gems[2].X, 86.0) && Near(L.Gems[2].Y, 44.0) && Near(L.Gems[0].W, 28.0));
	TestTrue(TEXT("560: High, Medium, Low 96 by 26 at 463, 1 apart"), Near(L.Heights[0].X, 463.0) && Near(L.Heights[0].W, 96.0) && Near(L.Heights[0].Y, 1.0)
		&& Near(L.Heights[1].Y, 28.0) && Near(L.Heights[2].Y, 55.0) && Near(L.Heights[2].H, 26.0));
	const HC::FLayout LM = HC::Layout(560.f, Accuracy);
	TestTrue(FString::Printf(TEXT("missile: Accuracy's box 67.66 wide, 14 in from the bar's right (%.2f)"), LM.RightWord.W), Near(LM.RightWord.W, 67.66, 1.0)
		&& Near(LM.RightWord.Right(), 436.0) && Near(LM.Slider.W, 440.0));
	// HUD sizes (2026-11-29): up to 1170, the bar up to its pictures' 1044.
	const HC::FLayout W = HC::Layout(1170.f, Power);
	TestTrue(FString::Printf(TEXT("1170: the power bar at the picture's width, 1044 (%.2f)"), W.Bar.W), Near(W.Bar.W, 1044.0));
	TestTrue(TEXT("1170: the heights' column at the right"), Near(W.Heights[0].X, 1073.0));
	TestTrue(FString::Printf(TEXT("860: the power bar 740 (%.2f)"), HC::Layout(860.f, Power).Bar.W), Near(HC::Layout(860.f, Power).Bar.W, 740.0));
	TestTrue(TEXT("narrower than 560 and wider than 1170: clamped"), Near(HC::Layout(300.f, Power).Bar.W, 440.0) && Near(HC::Layout(2000.f, Power).Heights[0].X, 1073.0));
	// The mark: at 0 at the slider's left, at 1 at its right less the mark; a pointer's value back.
	TestTrue(TEXT("mark at 0 and 1: at the bar's two ends"), Near(HC::MarkLeft(L, 0.f), 10.0) && Near(HC::MarkLeft(L, 1.f), 10.0 + 440.0 - 14.0));
	TestTrue(TEXT("the green at 0 and 1: at the bar's two ends"), Near(HC::BrightEnd(L, 0.f), 10.0) && Near(HC::BrightEnd(L, 1.f), 450.0));
	for (const float V : {0.f, .25f, .5f, 1.f})
	{
		TestTrue(FString::Printf(TEXT("the pointer at the mark's middle for %.2f gives %.2f"), V, V), Near(HC::ValueAt(L, HC::MarkLeft(L, V) + 7.f, 7.f), V));
		TestTrue(FString::Printf(TEXT("the green's end for %.2f is under the mark"), V), HC::BrightEnd(L, V) >= HC::MarkLeft(L, V) - .01f && HC::BrightEnd(L, V) <= HC::MarkLeft(L, V) + 14.01f);
	}
	// The bar picture's two parts at three lengths at every step: its left (with the pad) then its right pad, nothing stretched.
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const int32 Pad = Css(4.f, Step), Tex = Css(754.f, Step) + 2 * Pad;
		for (const float Len : {437.66f, 600.f, 754.f})
		{
			const int32 Bar = Css(Len, Step);
			const HC::FBarSpans S = HC::BarSpans(Bar, Tex, Pad, 0);
			const FString At = FString::Printf(TEXT("%d%%, bar %.2f: "), Step, Len);
			TestEqual(At + TEXT("the parts make the bar and its two pads"), S.LeftW + S.EndW, Bar + 2 * Pad);
			TestTrue(At + TEXT("the left part from the picture's left, the end its last pad"), S.LeftSrc == 0 && S.EndSrc + S.EndW == Tex && S.EndW == Pad);
		}
	}
	return true;
}

// 2026-11-29, three side items: the status bar's Character Information button opens the Character section on the page it last showed
// and a second click closes it; the combat bar shows in melee and missile whatever the Action Deck's hide rule says; the jump meter's
// window closing and opening writes no file unless a place or size changed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudSideItemsTest, "ACE.Personal.UI.Hud.SideItems",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudSideItemsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	using namespace PersonalUIHud;
	namespace HC = PersonalUIHudCombat;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudSideItems"));
	PersonalUIScale::SetTestStep(100);
	const FIntPoint Screen(1600, 900);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	D.SetScreen(Screen, 100);
	D.Options = FPersonalUIDeskOptions();
	PersonalUIWindows::CloseAll();
	SetCharacterForTests(TEXT("test/sideitems"));
	FHitScene Scene(DeskRoot(), Screen);
	SetVertical(false);
	OpenPiecesForTests();
	D.MoveTo(StatusId, FIntPoint(600, 800));
	Scene.Paint();
	// 1. The burden button, a real click: the Character section on its key page the first time; again: closed; on another page.
	const TSharedPtr<SPersonalUIStatusBar> Bar = PersonalUIWindows::Find(StatusId) ? SPersonalUIStatusBar::FindIn(PersonalUIWindows::Find(StatusId)->GetContent()) : nullptr;
	if (TestTrue(TEXT("the status bar"), Bar.IsValid()))
	{
		const int32 Character = PersonalUIMenu::FindSection(TEXT("Character"));
		PersonalUIMenu::SetLastShownPageForTests(Character, INDEX_NONE);
		auto Burden = [&]
		{
			Scene.Click(Middle(RectOf(Bar->GetButton(EIndicator::Burden))));
			const FString Front = PersonalUIMenu::FrontWindow();
			return Front.IsEmpty() ? FString(TEXT("none")) : PersonalUIMenu::Describe(Front);
		};
		const FString First = Burden();
		TestTrue(TEXT("first click: the Character section on its key page (Skills): ") + First, First.Contains(TEXT("Character")) && First.Contains(TEXT("Skills")));
		const FString Second = Burden();
		TestEqual(TEXT("second click: closed"), Second, FString(TEXT("none")));
		// The section shown on Titles by its key with the page named: the button opens Titles next time.
		PersonalUIMenu::SectionKey(Character, PersonalUIMenu::FindPage(Character, TEXT("Titles")), TEXT("test"));
		PersonalUIMenu::CloseAll(TEXT("test"));
		const FString Third = Burden();
		TestTrue(TEXT("the page it last showed (Titles): ") + Third, Third.Contains(TEXT("Character")) && Third.Contains(TEXT("Titles")));
		TestEqual(TEXT("and closed again"), Burden(), FString(TEXT("none")));
	}
	// 2. The combat bar in melee and missile with the Action Deck's "Hide native melee / missile bar" on (not with Advanced).
	for (const int32 Mode : {MeleeMode, MissileMode})
	{
		HC::FCombatState S = CombatState(Mode);
		S.bDeckHides = true;
		HC::SetStateForTests(S);
		HC::SyncWindowsForTests();
		TestTrue(FString::Printf(TEXT("mode %d with the deck's hide rule: the combat bar"), Mode), PersonalUIWindows::IsOpen(HC::CombatId));
		S.bAdvanced = true;
		HC::SetStateForTests(S);
		HC::SyncWindowsForTests();
		TestFalse(FString::Printf(TEXT("mode %d, Advanced: none"), Mode), PersonalUIWindows::IsOpen(HC::CombatId));
	}
	// 3. The jump meter: ten jumps (shown, then hidden) write neither file; a move writes them once.
	HC::FCombatState Peace = CombatState(PeaceMode);
	HC::SetStateForTests(Peace);
	HC::SyncWindowsForTests();
	PersonalUIWindows::Save();
	const int32 WindowsBefore = PersonalUIWindows::NumFileWritesForTests(), HudBefore = NumFileWritesForTests();
	for (int32 I = 0; I < 10; ++I)
	{
		HC::FCombatState Jump = Peace;
		Jump.Jump = .5f;
		HC::SetStateForTests(Jump);
		HC::SyncWindowsForTests();
		TestTrue(TEXT("jump held: the jump meter"), PersonalUIWindows::IsOpen(HC::JumpId));
		HC::SetStateForTests(Peace);
		HC::SyncWindowsForTests();
		TestFalse(TEXT("let go: closed"), PersonalUIWindows::IsOpen(HC::JumpId));
	}
	TestEqual(TEXT("ten jumps: the windows' file not written"), PersonalUIWindows::NumFileWritesForTests(), WindowsBefore);
	TestEqual(TEXT("ten jumps: the places file not written"), NumFileWritesForTests(), HudBefore);
	HC::FCombatState Jump = Peace;
	Jump.Jump = .5f;
	HC::SetStateForTests(Jump);
	HC::SyncWindowsForTests();
	D.MoveTo(HC::JumpId, FIntPoint(400, 300));
	PersonalUIWindows::Save();
	TestEqual(TEXT("a move: the places file written once"), NumFileWritesForTests(), HudBefore + 1);
	HC::SetStateForTests(Peace);
	HC::SyncWindowsForTests();
	TestEqual(TEXT("closed after the move: not written again"), NumFileWritesForTests(), HudBefore + 1);
	HC::SetStateForTests(TOptional<HC::FCombatState>());
	return true;
}

// The two windows: shown and hidden by the state, the combat bar's width dragged to its two limits through the frame's input path at
// every step and kept per character, its pieces laid out again at the new width.
namespace PersonalUIHudTests
{
	/** The first text block under a widget (the power bar's right word). */
	TSharedPtr<SWidget> FirstTextBlock(const TSharedPtr<SWidget>& W)
	{
		if (!W)
		{
			return nullptr;
		}
		if (W->GetType() == FName(TEXT("STextBlock")))
		{
			return W;
		}
		FChildren* Children = W->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			if (TSharedPtr<SWidget> Found = FirstTextBlock(Children->GetChildAt(I)))
			{
				return Found;
			}
		}
		return nullptr;
	}
}

// After-merge build 3: the combat bar's and the jump meter's right-hand word does not shake while the left edge is dragged. After each
// step of the drag (one prepass and paint), the word keeps its place from the bar's right end, at every step. Before, its place came from
// the bar's cached width of the frame before, so it moved by each step's change and back.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudCombatWordFollowsTest, "ACE.Personal.UI.Hud.CombatWordFollows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudCombatWordFollowsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	namespace HC = PersonalUIHudCombat;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudCombatWordFollows"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1600.f, Step), Css(900.f, Step));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		PersonalUIWindows::CloseAll();
		SetCharacterForTests(FString::Printf(TEXT("test/word%d"), Step));
		FHitScene Scene(DeskRoot(), Screen);
		HC::FCombatState Both = CombatState(MeleeMode);
		Both.Jump = .5f;
		HC::SetStateForTests(Both);
		HC::SyncWindowsForTests();
		Scene.Paint();
		for (const TCHAR* Id : {HC::CombatId, HC::JumpId})
		{
			const FString AtW = At + (Id == HC::CombatId ? TEXT("combat bar: ") : TEXT("jump meter: "));
			auto Bar = [Id]() -> TSharedPtr<SPersonalUICombatPowerBar>
			{
				const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(Id);
				if (!W)
				{
					return nullptr;
				}
				if (Id == HC::CombatId)
				{
					const TSharedPtr<SPersonalUICombatBar> C = SPersonalUICombatBar::FindIn(W->GetContent());
					return C ? C->GetPowerBar() : nullptr;
				}
				const TSharedPtr<SPersonalUIJumpMeter> J = SPersonalUIJumpMeter::FindIn(W->GetContent());
				return J ? J->GetBar() : nullptr;
			};
			D.MoveTo(Id, FIntPoint(Css(300.f, Step), Css(Id == HC::CombatId ? 300.f : 500.f, Step)));
			D.Options.bQuickShow = true;
			Scene.Paint();
			Scene.Paint();
			if (!TestTrue(AtW + TEXT("the power bar and its right word"), Bar() && FirstTextBlock(Bar()->GetRightWord()).IsValid()))
			{
				continue;
			}
			const int32 Rest = RectOf(FirstTextBlock(Bar()->GetRightWord())).Min.X - RectOf(Bar()).Max.X;
			const FIntRect Start = D.Rect(Id);
			const FIntPoint EdgeAt(Start.Min.X + 1, Start.Min.Y + Start.Height() / 2);
			Scene.Press(EdgeAt);
			if (!TestTrue(AtW + TEXT("the press sizes the left edge"), D.IsDragging() && D.GetDragZone() == EPersonalUIZone::Left))
			{
				Scene.Release(EdgeAt);
				continue;
			}
			int32 Changed = 0;
			FIntRect Before = Start;
			for (const float By : {-5.f, -17.f, -30.f, 12.f, 4.f, -48.f, 20.f, 31.f, -3.f, 6.f})
			{
				D.DragTo(FIntPoint(Css(By, Step), 0), false);
				Scene.PaintOnce();
				const FIntRect R = D.Rect(Id);
				Changed += R.Width() != Before.Width() ? 1 : 0;
				Before = R;
				const int32 Now = RectOf(FirstTextBlock(Bar()->GetRightWord())).Min.X - RectOf(Bar()).Max.X;
				TestEqual(AtW + FString::Printf(TEXT("left edge at %.0f css px: the word's place from the bar's right end (at rest %d)"), By, Rest), Now, Rest);
				TestEqual(AtW + FString::Printf(TEXT("left edge at %.0f css px: the right end stays"), By), R.Max.X, Start.Max.X);
			}
			Scene.Release(EdgeAt);
			TestTrue(AtW + TEXT("the drag changed the width in several frames"), Changed >= 3);
			D.Options = FPersonalUIDeskOptions();
		}
		HC::SetStateForTests({});
	}
	PersonalUIScale::SetTestStep(0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudCombatWindowTest, "ACE.Personal.UI.Hud.CombatWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudCombatWindowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	namespace HC = PersonalUIHudCombat;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudCombatWindow"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1600.f, Step), Css(900.f, Step));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		PersonalUIWindows::CloseAll();
		SetCharacterForTests(FString::Printf(TEXT("test/one%d"), Step));
		FHitScene Scene(DeskRoot(), Screen);
		auto Show = [&](const HC::FCombatState& S)
		{
			HC::SetStateForTests(S);
			HC::SyncWindowsForTests();
			Scene.Paint();
			return FIntPoint(PersonalUIWindows::IsOpen(HC::CombatId) ? 1 : 0, PersonalUIWindows::IsOpen(HC::JumpId) ? 1 : 0);
		};
		TestEqual(At + TEXT("peace: neither"), Show(CombatState(PeaceMode)), FIntPoint(0, 0));
		TestEqual(At + TEXT("melee: the combat bar"), Show(CombatState(MeleeMode)), FIntPoint(1, 0));
		// Fixes after build 4b: the window ends at the drawn outer edge (the thin line and the dark edge, 2 lines of max(1, 1 css px)).
		const int32 Edge = 2 * FMath::Max(1, Css(1.f, Step));
		TestEqual(At + TEXT("560 by 82, and the drawn edge"), D.Rect(HC::CombatId).Size(), FIntPoint(Css(554.f, Step) + 2 * Css(3.f, Step) + 2 * Edge, Css(76.f, Step) + 2 * Css(3.f, Step) + 2 * Edge));
		TestEqual(At + TEXT("magic: nothing"), Show(CombatState(MagicMode)), FIntPoint(0, 0));
		TestEqual(At + TEXT("missile: the combat bar"), Show(CombatState(MissileMode)), FIntPoint(1, 0));
		HC::FCombatState Adv = CombatState(MeleeMode);
		Adv.bAdvanced = true;
		TestEqual(At + TEXT("Advanced at rest: nothing"), Show(Adv), FIntPoint(0, 0));
		Adv.bCharging = true;
		TestEqual(At + TEXT("Advanced, charging: the power bar in the jump meter's window"), Show(Adv), FIntPoint(0, 1));
		TestEqual(At + TEXT("the jump meter 560 by 32, and the drawn edge"), D.Rect(HC::JumpId).Size(), FIntPoint(Css(554.f, Step) + 2 * Css(3.f, Step) + 2 * Edge, Css(26.f, Step) + 2 * Css(3.f, Step) + 2 * Edge));
		const TSharedPtr<SPersonalUIJumpMeter> JM = SPersonalUIJumpMeter::FindIn(PersonalUIWindows::Find(HC::JumpId)->GetContent());
		TestTrue(At + TEXT("its bar is the Advanced power bar: Power"), JM && JM->GetBar() && JM->GetBar()->GetKind() == SPersonalUICombatPowerBar::EKind::Advanced
			&& JM->GetBar()->GetRightText() == TEXT("Power"));
		HC::FCombatState Jump = CombatState(MeleeMode);
		Jump.Jump = .5f;
		TestEqual(At + TEXT("jump held in melee: both"), Show(Jump), FIntPoint(1, 1));
		const TSharedPtr<SPersonalUIJumpMeter> JM2 = SPersonalUIJumpMeter::FindIn(PersonalUIWindows::Find(HC::JumpId)->GetContent());
		Scene.Paint();
		TestTrue(At + TEXT("the jump bar: Height, half filled"), JM2 && JM2->GetBar() && JM2->GetBar()->GetRightText() == TEXT("Height")
			&& FMath::Abs(JM2->GetBar()->BrightPx() - Css(270.f, Step)) <= 1);
		// The windows' convention (2026-11-30, gvbz: af72b9dd4's drag from anywhere taken back for every piece but the vitals): the jump
		// meter does not move from anywhere; its bar takes no press (it only shows the jump), so it is the window's free part, as before
		// af72b9dd4: unlocked, a drag on it moves the jump meter; locked, it stays.
		if (JM2 && JM2->GetBar())
		{
			const FPersonalUIWindowSpec* JumpSpec = D.FindSpec(HC::JumpId);
			TestTrue(At + TEXT("the jump meter does not move from anywhere (only the vitals do)"), JumpSpec && !JumpSpec->bMoveFromAnywhere);
			const FIntPoint Before = D.Rect(HC::JumpId).Min;
			D.Options.bUiLocked = true;
			PreprocessedDrag(Scene, Middle(RectOf(JM2->GetBar())), FIntPoint(30, -20));
			TestEqual(At + TEXT("locked: a drag on the jump bar: the jump meter stays"), D.Rect(HC::JumpId).Min, Before);
			D.Options.bUiLocked = false;
			PreprocessedDrag(Scene, Middle(RectOf(JM2->GetBar())), FIntPoint(30, -20));
			TestEqual(At + TEXT("unlocked: a drag on the jump bar (its free part) moves the jump meter"), D.Rect(HC::JumpId).Min - Before, FIntPoint(30, -20));
			D.MoveTo(HC::JumpId, Before);
			D.Options = FPersonalUIDeskOptions();
			Scene.Paint();
		}
		HC::FCombatState Deck = CombatState(MeleeMode);
		Deck.bDeckHides = true;
		TestEqual(At + TEXT("the Action Deck's hide rule no longer applies: the combat bar"), Show(Deck), FIntPoint(1, 0));
		// The width dragged by the right edge with Quick-show held (the windows' rule), past the widest.
		Show(CombatState(MeleeMode));
		D.MoveTo(HC::CombatId, FIntPoint(Css(100.f, Step), Css(300.f, Step)));
		D.Options.bQuickShow = true;
		Scene.Paint();
		FIntRect R = D.Rect(HC::CombatId);
		const FIntPoint Right(R.Max.X - 1, R.Min.Y + R.Height() / 2);
		const TSharedPtr<SWidget> Took = Scene.Press(Right);
		TestTrue(At + TEXT("the right edge's press is the frame's (sizing)"), Took.IsValid() && D.IsDragging() && D.GetDragZone() == EPersonalUIZone::Right);
		D.DragTo(FIntPoint(Css(900.f, Step), 0), false);
		Scene.Release(Right + FIntPoint(Css(900.f, Step), 0));
		Scene.Paint();
		TestEqual(At + TEXT("dragged past the widest: 1170"), D.Rect(HC::CombatId).Width(), Css(1164.f, Step) + 2 * Css(3.f, Step) + 2 * Edge);
		TestTrue(At + TEXT("kept as 1170 css px"), FMath::IsNearlyEqual(HC::WidthCss(), 1170.f, 1.f));
		// The pieces laid out again at 1170: the power bar at the picture's 1044, the heights at the right end.
		{
			HC::SetStateForTests(CombatState(MeleeMode));
			const TSharedPtr<SPersonalUICombatBar> Bar = SPersonalUICombatBar::FindIn(PersonalUIWindows::Find(HC::CombatId)->GetContent());
			Scene.Paint();
			Bar->Tick(Bar->GetCachedGeometry(), 0.0, 0.f);
			Scene.Paint();
			const FIntRect W = D.Rect(HC::CombatId);
			const FIntRect P = RectOf(Bar->GetPowerBar()), H = RectOf(Bar->GetHeightButton(HC::High));
			TestTrue(At + FString::Printf(TEXT("1170: the power bar %d px (1044 css)"), P.Width()), FMath::Abs(P.Width() - Css(1044.f, Step)) <= 1);
			TestTrue(At + TEXT("1170: High's right end 1 in from the ground's (the window less the drawn edge)"), H.Max.X == W.Max.X - Edge - Css(1.f, Step));
		}
		// Back by the left edge past the narrowest.
		R = D.Rect(HC::CombatId);
		const FIntPoint Left(R.Min.X, R.Min.Y + R.Height() / 2);
		Scene.Press(Left);
		TestTrue(At + TEXT("the left edge sizes"), D.IsDragging() && D.GetDragZone() == EPersonalUIZone::Left);
		D.DragTo(FIntPoint(Css(1000.f, Step), 0), false);
		Scene.Release(Left + FIntPoint(Css(1000.f, Step), 0));
		Scene.Paint();
		TestTrue(At + TEXT("dragged past the narrowest: 560"), FMath::IsNearlyEqual(HC::WidthCss(), 560.f, 1.f));
		TestNotEqual(At + TEXT("no sizing by the top edge"), D.ZoneAt(HC::CombatId, FIntPoint(D.Rect(HC::CombatId).Width() / 2, 0)), EPersonalUIZone::Top);
		D.Options = FPersonalUIDeskOptions();
		TestFalse(At + TEXT("locked: the frame does nothing"), D.CanManipulate(HC::CombatId));
		// Kept per character.
		HC::SetWidthCss(700.f);
		const FIntRect First = D.Rect(HC::CombatId);
		SetCharacterForTests(FString::Printf(TEXT("test/two%d"), Step));
		TestTrue(At + TEXT("another character: its own width (560)"), FMath::IsNearlyEqual(HC::WidthCss(), 560.f, 1.f));
		SetCharacterForTests(FString::Printf(TEXT("test/one%d"), Step));
		TestEqual(At + TEXT("the first character's width and place again"), D.Rect(HC::CombatId), First);

		// HUD sizes (2026-11-29): the jump meter's width, 560 to 1170 by its left or right edge, kept per character; its bar the width less 20.
		HC::FCombatState Jumping = CombatState(PeaceMode);
		Jumping.Jump = .5f;
		TestEqual(At + TEXT("jump held: the jump meter"), Show(Jumping), FIntPoint(0, 1));
		D.MoveTo(HC::JumpId, FIntPoint(Css(100.f, Step), Css(500.f, Step)));
		D.Options.bQuickShow = true;
		Scene.Paint();
		auto JumpBarPx = [&]()
		{
			const TSharedPtr<SPersonalUIJumpMeter> M = SPersonalUIJumpMeter::FindIn(PersonalUIWindows::Find(HC::JumpId)->GetContent());
			Scene.Paint();
			return M && M->GetBar() ? RectOf(M->GetBar()) : FIntRect();
		};
		R = D.Rect(HC::JumpId);
		const FIntPoint JRight(R.Max.X - 2, R.Min.Y + R.Height() / 2);
		Scene.Press(JRight);
		TestTrue(At + TEXT("the jump meter's right edge sizes"), D.IsDragging() && D.GetDragZone() == EPersonalUIZone::Right);
		D.DragTo(FIntPoint(Css(900.f, Step), 0), false);
		Scene.Release(JRight + FIntPoint(Css(900.f, Step), 0));
		Scene.Paint();
		TestTrue(At + TEXT("the jump meter dragged past the widest: 1170"), FMath::IsNearlyEqual(HC::JumpWidthNowCss(), 1170.f, 1.f)
			&& D.Rect(HC::JumpId).Width() == Css(1164.f, Step) + 2 * Css(3.f, Step) + 2 * Edge);
		{
			// The ground: the window less the drawn edge.
			const FIntRect B = JumpBarPx(), J = D.Rect(HC::JumpId).Inner(FIntPoint(Edge, Edge));
			// 10 in from both ends; at the widest its right end a pixel further in where rounding makes the window a pixel wider than 1164 + 6
			// css px and the bar would pass its pictures' 1150 (120% and 140%), as the combat bar's power bar is kept to its pictures.
			const int32 Picture = FPersonalUIStyle::Get().SizePx(TEXT("jump_bar_empty")).X - 2 * FPersonalUIStyle::Get().PadPx(TEXT("jump_bar_empty"));
			TestTrue(At + FString::Printf(TEXT("1170: the jump bar 10 in from both ends (%d to %d in %d to %d; its pictures %d)"), B.Min.X, B.Max.X, J.Min.X, J.Max.X, Picture),
				B.Min.X == J.Min.X + Css(10.f, Step) && B.Max.X == FMath::Min(J.Max.X - Css(10.f, Step), B.Min.X + Picture) && J.Max.X - Css(10.f, Step) - B.Max.X <= 1);
		}
		R = D.Rect(HC::JumpId);
		const FIntPoint JLeft(R.Min.X + 1, R.Min.Y + R.Height() / 2);
		Scene.Press(JLeft);
		TestTrue(At + TEXT("the jump meter's left edge sizes"), D.IsDragging() && D.GetDragZone() == EPersonalUIZone::Left);
		D.DragTo(FIntPoint(Css(1000.f, Step), 0), false);
		Scene.Release(JLeft + FIntPoint(Css(1000.f, Step), 0));
		Scene.Paint();
		TestTrue(At + TEXT("the jump meter dragged past the narrowest: 560"), FMath::IsNearlyEqual(HC::JumpWidthNowCss(), 560.f, 1.f));
		TestEqual(At + TEXT("560: the jump bar 540"), JumpBarPx().Width(), D.Rect(HC::JumpId).Width() - 2 * Edge - 2 * Css(10.f, Step));
		D.Options = FPersonalUIDeskOptions();
		// The console, kept per character (the window closed and opened again keeps it).
		GEngine->Exec(nullptr, TEXT("personal.UI.Combat jumpwidth 860"));
		Show(CombatState(PeaceMode));
		TestEqual(At + TEXT("jump let go: no jump meter"), PersonalUIWindows::IsOpen(HC::JumpId), false);
		Show(Jumping);
		TestTrue(At + TEXT("the console's 860 kept"), FMath::IsNearlyEqual(HC::JumpWidthNowCss(), 860.f, 1.f) && D.Rect(HC::JumpId).Width() == Css(854.f, Step) + 2 * Css(3.f, Step) + 2 * Edge);
		const FIntRect JFirst = D.Rect(HC::JumpId);
		SetCharacterForTests(FString::Printf(TEXT("test/two%d"), Step));
		TestTrue(At + TEXT("another character: its own jump meter width (560)"), FMath::IsNearlyEqual(HC::JumpWidthNowCss(), 560.f, 1.f));
		SetCharacterForTests(FString::Printf(TEXT("test/one%d"), Step));
		TestEqual(At + TEXT("the first character's jump meter width and place again"), D.Rect(HC::JumpId), JFirst);
		// The Advanced power bar in this window follows the width.
		HC::FCombatState Adv2 = CombatState(MeleeMode);
		Adv2.bAdvanced = true;
		Adv2.bCharging = true;
		Show(Adv2);
		{
			const TSharedPtr<SPersonalUIJumpMeter> M = SPersonalUIJumpMeter::FindIn(PersonalUIWindows::Find(HC::JumpId)->GetContent());
			Scene.Paint();
			TestTrue(At + TEXT("the Advanced power bar as wide as the jump bar (860 less 20)"), M && M->GetBar() && M->GetBar()->GetKind() == SPersonalUICombatPowerBar::EKind::Advanced
				&& RectOf(M->GetBar()).Width() == D.Rect(HC::JumpId).Width() - 2 * Edge - 2 * Css(10.f, Step));
		}
		HC::SetJumpWidthCss(HC::JumpWidthCss);
	}
	FString Text;
	FFileHelper::LoadFileToString(Text, *SavePath());
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		TestTrue(FString::Printf(TEXT("%d%%: the places file keeps the combat bar per character"), Step), Text.Contains(FString::Printf(TEXT("test/one%d\""), Step))
			&& Text.Contains(FString::Printf(TEXT("test/two%d\""), Step)) && Text.Contains(PersonalUIHudCombat::CombatId));
	}
	TestTrue(TEXT("the places file keeps the jump meter per character"), Text.Contains(PersonalUIHudCombat::JumpId));
	return true;
}

// Clicks and keys through the widgets and retail's own paths on a real binder (the DAT layout, a client in the world with a creature
// selected, a player controller's input): the attack message sent for each height and power, the charge at release, hold and repeat,
// the mark by the bar and the keys, the toggles shared with the Settings page, the show and hide rules per mode and option, the jump.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudCombatClicksTest, "ACE.Personal.UI.Hud.CombatClicks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudCombatClicksTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	namespace HC = PersonalUIHudCombat;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudCombatClicks"));
	ACEInputBindings::Reload();
	ACEInputBindings::BeginEdit();
	ACEInputBindings::Defaults();
	ACEInputBindings::Commit();
	ON_SCOPE_EXIT { ACEInputBindings::Reload(); };
	// A game world with its game instance (the client and its session, as retail's PvP test).
	const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	World->SetGameInstance(GI);
	Context.OwningGameInstance = GI;
	Context.SetCurrentWorld(World);
	GI->Init();
	ON_SCOPE_EXIT { GI->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
	UACEClientSubsystem* Client = GI->GetSubsystem<UACEClientSubsystem>();
	UACEDatSubsystem* Dat = GI->GetSubsystem<UACEDatSubsystem>();
	if (!TestTrue(TEXT("the client and its session"), Client && Client->GetSession().IsValid() && Dat) || !TestTrue(TEXT("Retail DAT files"), Dat->LoadDatDirectory(ACETestDatDirectory())))
	{
		return false;
	}
	FACESession& Session = *Client->GetSession();
	const int32 Player = 0x50000001, Target = 0x80001234;
	FPersonalNewInterface::SetInWorldForTests(Session, Player);
	FACEWorldObject Self;
	Self.Guid = Player;
	Self.Name = TEXT("+Gvbz");
	Self.bIsPlayer = Self.bIsSelf = true;
	Self.ItemType = ACEItemType::Creature;
	FPersonalNewInterface::AddWorldObjectForTests(Session, Self);
	FACEWorldObject Monster;
	Monster.Guid = Target;
	Monster.Name = TEXT("Drudge Ravener");
	Monster.ItemType = ACEItemType::Creature;
	Monster.ObjectDescriptionFlags = ACEObjectDescFlag::Attackable;
	FPersonalNewInterface::AddWorldObjectForTests(Session, Monster);
	// A player controller whose input the binder's key handler reads.
	APlayerController* PC = World->SpawnActor<APlayerController>();
	PC->PlayerInput = NewObject<UPlayerInput>(PC);
	auto Key = [PC](FKey K, bool bDown)
	{
		const FInputKeyEventArgs Event = FInputKeyEventArgs::CreateSimulated(K, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f);
		PC->InputKey(Event);
		PC->PlayerInput->InputKey(Event);
		PC->PlayerInput->ProcessInputStack({}, 1.f / 90.f, false);
	};
	// The binder from the DAT layout (as the run 1 clicks test).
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
	auto* Binder = NewObject<UACEUIGameplayBinder>();
	Binder->Initialize(Client, Manager, Canvas, nullptr);
	Canvas->SetGameplayBinder(Binder);
	FCombatSent Out;
	ON_SCOPE_EXIT
	{
		SetBinderForTests(nullptr);
		Binder->Shutdown();
		Canvas->SetGameplayBinder(nullptr);
		Manager->Shutdown();
	};
	SetBinderForTests(Binder);
	// As in the game: the toolbar's registration of retail's combat window (in every mode since run 2).
	PersonalUITargetToolbar::RegisterReplacedWindows();
	ON_SCOPE_EXIT { PersonalUITargetToolbar::UnregisterReplacedWindows(); };
	TestTrue(TEXT("retail's combat window replaced in every mode"), FPersonalNewInterface::IsWindowReplaced(HC::RetailCombatWindow));
	Client->SelectObject(Target);
	Binder->HandleSelectionChanged(Client->GetSelectedObject());
	Binder->SyncCombatModeFromServer(MeleeMode);
	FPersonalNewInterface::TickCombatForTests(Binder);
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 900);
	D.SetScreen(Screen, 100);
	SetCharacterForTests(TEXT("test/combat"));
	HC::SyncWindowsForTests();
	TestTrue(TEXT("melee: the own combat bar"), PersonalUIWindows::IsOpen(HC::CombatId) && !PersonalUIWindows::IsOpen(HC::JumpId));
	TestFalse(TEXT("melee: retail's combat window stays hidden"), FPersonalNewInterface::IsRetailElementShown(Binder, HC::RetailCombatWindow));
	D.MoveTo(HC::CombatId, FIntPoint(400, 600));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUICombatBar> Bar = SPersonalUICombatBar::FindIn(PersonalUIWindows::Find(HC::CombatId)->GetContent());
	if (!TestTrue(TEXT("the combat bar's widget"), Bar.IsValid()))
	{
		return false;
	}
	auto AttackDone = [&]
	{
		// The server's AttackDone (no error): the binder's next tick ends the request (as retail's tests answer it).
		FACEBinaryWriter W;
		W.WriteUInt32(ACEOpcode::GameEvent);
		W.WriteUInt32(uint32(Player));
		W.WriteUInt32(1);
		W.WriteUInt32(ACEGameEvent::AttackDone);
		W.WriteUInt32(0);
		FPersonalNewInterface::HandleGameMessageForTests(Session, W.GetData());
		FPersonalNewInterface::TickCombatForTests(Binder);
	};
	const uint32 MeleeAttack = ACEGameAction::TargetedMeleeAttack, MissileAttack = ACEGameAction::TargetedMissileAttack;

	// The mark by a press and a drag on the power bar (retail's slider): its middle goes to the pointer.
	{
		const FIntRect P = RectOf(Bar->GetPowerBar());
		const HC::FLayout L = HC::Layout(HC::WidthCss(), HC::RightWordCss(MeleeMode));
		const FIntPoint At25(P.Min.X + FMath::RoundToInt(HC::BrightEnd(L, .25f) - L.Bar.X), P.Min.Y + P.Height() / 2);
		const FIntPoint At75(P.Min.X + FMath::RoundToInt(HC::BrightEnd(L, .75f) - L.Bar.X), P.Min.Y + P.Height() / 2);
		const TSharedPtr<SWidget> Took = Scene.Press(At25);
		TestTrue(TEXT("the bar's press is the power bar's"), Took == Bar->GetPowerBar());
		TestTrue(FString::Printf(TEXT("a press at 0.25 sets the binder's mark (%.3f)"), HC::State().Mark), Near(HC::State().Mark, .25, .01));
		Scene.Move(At75);
		Scene.Release(At75);
		TestTrue(FString::Printf(TEXT("dragged to 0.75 (%.3f)"), HC::State().Mark), Near(HC::State().Mark, .75, .01));
		Scene.Paint();
		const FIntRect M = Bar->GetPowerBar()->MarkRectPx();
		// 2026-11-30 (gvbz, audit): the bright part ends at the value's share of the bar, under the mark.
		TestTrue(TEXT("the mark drawn at the chosen value, the bright part ending under it"), Bar->GetPowerBar()->BrightPx() >= M.Min.X - 1 && Bar->GetPowerBar()->BrightPx() <= M.Max.X + 1);
		// The windows' convention (2026-11-30, gvbz: af72b9dd4's drag from anywhere taken back for every piece but the vitals): unlocked,
		// a drag that starts on the power bar, a toggle or a height button is that part's own and the combat bar stays (the power bar's
		// mark follows the pointer; a toggle released off it does nothing); a drag on its free part (the ground away from its parts) moves
		// it. This world's subsystem reads the desk's options from the client's lock every frame: unlocked through it for this part.
		PersonalUIWindows::SetOptionsSource([] { FPersonalUIDeskOptions O; O.bUiLocked = false; return O; });
		D.Options.bUiLocked = false;
		const FPersonalUIWindowSpec* CombatSpec = D.FindSpec(HC::CombatId);
		TestTrue(TEXT("the combat bar does not move from anywhere (only the vitals do)"), CombatSpec && !CombatSpec->bMoveFromAnywhere);
		const FIntPoint Before = D.Rect(HC::CombatId).Min;
		PreprocessedDrag(Scene, At25, FIntPoint(At75.X - At25.X, -30));
		TestEqual(TEXT("unlocked: a drag on the power bar: the combat bar stays"), D.Rect(HC::CombatId).Min, Before);
		TestTrue(FString::Printf(TEXT("unlocked: the drag is the power bar's own (the mark followed to 0.75: %.3f)"), HC::State().Mark), Near(HC::State().Mark, .75, .02));
		const bool bToggleWas = HC::IsToggleOn(HC::State(), 0);
		PreprocessedDrag(Scene, Middle(RectOf(Bar->GetToggle(0))), FIntPoint(-40, 30));
		TestEqual(TEXT("unlocked: a drag on a toggle: the combat bar stays"), D.Rect(HC::CombatId).Min, Before);
		TestEqual(TEXT("unlocked: the toggle released off it does nothing"), HC::IsToggleOn(HC::State(), 0), bToggleWas);
		if (const TSharedPtr<SPersonalUIHeightButton> High = Bar->GetHeightButton(HC::High))
		{
			PreprocessedDrag(Scene, Middle(RectOf(High)), FIntPoint(0, -40));
			TestEqual(TEXT("unlocked: a drag on a height button: the combat bar stays"), D.Rect(HC::CombatId).Min, Before);
			AttackDone();
		}
		// The free part: a point of the bar inside its frame, as far from every part as there is.
		{
			const FIntRect Whole = RectOf(Bar);
			TArray<FIntRect> Parts = {RectOf(Bar->GetPowerBar())};
			for (int32 T = 0; Bar->GetToggle(T); ++T)
			{
				Parts.Add(RectOf(Bar->GetToggle(T)));
			}
			for (const uint32 H : {HC::High, HC::Medium, HC::Low})
			{
				if (const TSharedPtr<SPersonalUIHeightButton> B = Bar->GetHeightButton(H))
				{
					Parts.Add(RectOf(B));
				}
			}
			const int32 In = PersonalUISizes::CssPx(HC::FrameCss, 100) + 3;
			FIntPoint Free(-1, -1);
			int32 Best = -1;
			for (int32 Y = Whole.Min.Y + In; Y < Whole.Max.Y - In; ++Y)
			{
				for (int32 X = Whole.Min.X + In; X < Whole.Max.X - In; ++X)
				{
					int32 Room = MAX_int32;
					for (const FIntRect& R : Parts)
					{
						const int32 DX = FMath::Max3(R.Min.X - X, 0, X - R.Max.X), DY = FMath::Max3(R.Min.Y - Y, 0, Y - R.Max.Y);
						Room = FMath::Min(Room, FMath::Max(DX, DY));
					}
					if (Room > Best)
					{
						Best = Room;
						Free = FIntPoint(X, Y);
					}
				}
			}
			TestTrue(FString::Printf(TEXT("a free point of the combat bar (%d px from the nearest part)"), Best), Best >= 2);
			PreprocessedDrag(Scene, Free, FIntPoint(40, -30));
			TestEqual(TEXT("unlocked: a drag on the combat bar's free part moves it"), D.Rect(HC::CombatId).Min - Before, FIntPoint(40, -30));
			D.MoveTo(HC::CombatId, Before);
			Scene.Paint();
		}
		PersonalUIWindows::SetOptionsSource(nullptr);
		D.Options = FPersonalUIDeskOptions();
		Scene.Paint();
	}

	// Each height by a press and hold on its button (retail's pointer press), at three marks and holds: the attack sent at release.
	struct FCase
	{
		float Mark;
		double Held;
	};
	for (const uint32 H : {HC::High, HC::Medium, HC::Low})
	{
		for (const FCase C : {FCase{0.f, .3}, FCase{.5f, .3}, FCase{0.f, 2.0}})
		{
			const FString At = FString::Printf(TEXT("%s, mark %.2f, held %.1f s: "), HC::HeightLabel(H), C.Mark, C.Held);
			HC::SetMark(C.Mark, TEXT("test"));
			Out.Sent.Reset();
			const TSharedPtr<SPersonalUIHeightButton> Button = Bar->GetHeightButton(H);
			const FIntPoint Mid = Middle(RectOf(Button));
			TestTrue(At + TEXT("the press is the button's"), Scene.Press(Mid) == Button);
			TestTrue(At + TEXT("charging at that height"), HC::State().bCharging && HC::State().Height == H);
			FPersonalNewInterface::SetCombatChargeStartForTests(Binder, C.Held);
			FPersonalNewInterface::TickCombatForTests(Binder);
			TestEqual(At + TEXT("held: nothing sent yet"), Out.Of(MeleeAttack).Num(), 0);
			if (C.Held > 1.0)
			{
				TestTrue(At + TEXT("held past a second: the charge stays full"), Near(HC::State().Charge, 1.0));
			}
			Scene.Release(Mid);
			FPersonalNewInterface::TickCombatForTests(Binder);
			const float Want = HC::ReleasePower(C.Mark, HC::ChargeAt(C.Held, false), false);
			if (Want > HC::ChargeAt(C.Held, false) + .01f)
			{
				// Released under the mark: retail builds on to the mark before it attacks (ReleasedAttackPower), then sends it.
				TestEqual(At + TEXT("released under the mark: still building, nothing sent"), Out.Of(MeleeAttack).Num(), 0);
				FPersonalNewInterface::SetCombatChargeStartForTests(Binder, double(Want) + .05);
				FPersonalNewInterface::TickCombatForTests(Binder);
			}
			const TArray<TPair<uint32, TArray<uint8>>> Sent = Out.Of(MeleeAttack);
			if (TestEqual(At + TEXT("one TargetedMeleeAttack"), Sent.Num(), 1))
			{
				const FAttack A = ReadAttack(Sent[0].Value);
				TestTrue(At + FString::Printf(TEXT("the target, height %u, power %.3f (wanted %.3f, the binder's maths)"), A.Height, A.Power, Want),
					A.Guid == uint32(Target) && A.Height == H && Near(A.Power, Want, .03));
			}
			AttackDone();
		}
	}

	// The keys through retail's key handler (the player controller's input): the mark's steps and each height held and released.
	HC::SetMark(.5f, TEXT("test"));
	Key(EKeys::Insert, true);
	Binder->PollKeyboardActions(PC);
	TestTrue(FString::Printf(TEXT("Melee: Decrease Power (Insert): one step down (%.3f)"), HC::State().Mark), Near(HC::State().Mark, HC::StepMark(.5f, -1)));
	Key(EKeys::Insert, false);
	Binder->PollKeyboardActions(PC);
	Key(EKeys::PageUp, true);
	Binder->PollKeyboardActions(PC);
	TestTrue(TEXT("Melee: Increase Power (PageUp): back up"), Near(HC::State().Mark, .5));
	Key(EKeys::PageUp, false);
	Binder->PollKeyboardActions(PC);
	struct FKeyCase
	{
		FKey K;
		uint32 H;
	};
	for (const FKeyCase KC : {FKeyCase{EKeys::Delete, HC::Low}, FKeyCase{EKeys::End, HC::Medium}, FKeyCase{EKeys::PageDown, HC::High}})
	{
		const FString At = FString::Printf(TEXT("the %s key: "), HC::HeightLabel(KC.H));
		Out.Sent.Reset();
		Key(KC.K, true);
		Binder->PollKeyboardActions(PC);
		TestTrue(At + TEXT("charging at its height"), HC::State().bCharging && HC::State().Height == KC.H);
		Scene.Paint();
		TestTrue(At + TEXT("the own bar shows the chosen height (the gold arrows)"), Bar->GetHeightButton(KC.H)->GetPiece().ToString().StartsWith(TEXT("height_btn_current")));
		FPersonalNewInterface::SetCombatChargeStartForTests(Binder, 2.0);
		FPersonalNewInterface::TickCombatForTests(Binder);
		TestTrue(At + TEXT("the bar's bright part follows the charge"), Near(HC::BarValue(HC::State()), 1.0));
		Key(KC.K, false);
		Binder->PollKeyboardActions(PC);
		FPersonalNewInterface::TickCombatForTests(Binder);
		const TArray<TPair<uint32, TArray<uint8>>> Sent = Out.Of(MeleeAttack);
		if (TestEqual(At + TEXT("released: one attack"), Sent.Num(), 1))
		{
			const FAttack A = ReadAttack(Sent[0].Value);
			TestTrue(At + FString::Printf(TEXT("height %u at full power (%.3f)"), A.Height, A.Power), A.Height == KC.H && Near(A.Power, 1.0, .01));
		}
		AttackDone();
	}

	// The toggles: a click is retail's check box click (the character option, sent), and the Settings page shows the same.
	PersonalUISettings::FEnv Env;
	Env.Options1 = [&Session] { return Session.GetCharacterOptions1(); };
	Env.Options2 = [&Session] { return Session.GetCharacterOptions2(); };
	Env.SendOption = [Client](int32 Option, bool bOn) { Client->SendSetSingleCharacterOption(Option, bOn); };
	Env.SyncRetailOption = [Binder](int32 Option, bool bOn) { FPersonalNewInterface::SyncRetailCharacterOption(Binder, Option, bOn); };
	PersonalUISettings::ResetForTests();
	PersonalUISettings::SetEnvForTests(&Env);
	ON_SCOPE_EXIT { PersonalUISettings::SetEnvForTests(nullptr); PersonalUISettings::ResetForTests(); };
	const int32 Options[3] = {0x00, 0x0D, 0x07};
	for (int32 I = 0; I < 3; ++I)
	{
		const FString At = FString::Printf(TEXT("%s: "), HC::ToggleLabel(I));
		const bool bBefore = HC::IsToggleOn(HC::State(), I);
		Out.Sent.Reset();
		const TSharedPtr<SPersonalUICombatToggle> T = Bar->GetToggle(I);
		TestTrue(At + TEXT("the click is the toggle's"), Scene.Click(Middle(RectOf(T))) == T);
		TestEqual(At + TEXT("the option switched"), Client->IsCharacterOptionSet(Options[I]), !bBefore);
		TestEqual(At + TEXT("the bar shows it"), HC::IsToggleOn(HC::State(), I), !bBefore);
		TestEqual(At + TEXT("SetSingleCharacterOption sent"), Out.Of(ACEGameAction::SetSingleCharacterOption).Num(), 1);
		TestEqual(At + TEXT("the Settings page shows the same"), PersonalUISettings::IsOptionSet(Options[I]), !bBefore);
		Scene.Paint();
		TestEqual(At + TEXT("its symbol"), T->GetSymbolPiece().ToString().EndsWith(!bBefore ? TEXT("_on") : TEXT("_off")), true);
		Bar->ShowTipFor(I, FVector2D(Middle(RectOf(T))));
		TestEqual(At + TEXT("its tooltip"), Bar->GetOpenTip(), FString(HC::ToggleLabel(I)));
		Bar->CloseTip();
		// The other way: the Settings page's change shows on the bar.
		PersonalUISettings::SetCharacterOption(Options[I], bBefore, TEXT("test"));
		FPersonalNewInterface::TickCombatForTests(Binder);
		TestEqual(At + TEXT("changed on the Settings page: the bar shows it"), HC::IsToggleOn(HC::State(), I), bBefore);
	}

	// Repeat: Auto Repeat on, an attack at the mark repeats; the refill stops at the mark; a new mark is sent with the next repeat.
	if (!Client->IsCharacterOptionSet(0x00))
	{
		Scene.Click(Middle(RectOf(Bar->GetToggle(0))));
	}
	FPersonalNewInterface::TickCombatForTests(Binder);
	TestTrue(TEXT("Auto Repeat on"), HC::State().bAutoRepeat);
	HC::SetMark(.5f, TEXT("test"));
	Out.Sent.Reset();
	{
		const FIntPoint Mid = Middle(RectOf(Bar->GetHeightButton(HC::Medium)));
		Scene.Press(Mid);
		FPersonalNewInterface::SetCombatChargeStartForTests(Binder, .3);
		Scene.Release(Mid);
		FPersonalNewInterface::TickCombatForTests(Binder);
		FPersonalNewInterface::SetCombatChargeStartForTests(Binder, .55);
		FPersonalNewInterface::TickCombatForTests(Binder);
	}
	TestEqual(TEXT("repeat: the first attack"), Out.Of(MeleeAttack).Num(), 1);
	TestTrue(TEXT("repeat: the binder repeats"), HC::State().bRepeating);
	AttackDone();
	FPersonalNewInterface::SetCombatChargeStartForTests(Binder, 2.0);
	FPersonalNewInterface::TickCombatForTests(Binder);
	TestTrue(FString::Printf(TEXT("repeat: the refill stops at the mark (%.3f)"), HC::State().Charge), Near(HC::State().Charge, .5, .01) && Near(HC::BarValue(HC::State()), .5, .01));
	HC::SetMark(.75f, TEXT("test"));
	Out.Sent.Reset();
	AttackDone();
	{
		const TArray<TPair<uint32, TArray<uint8>>> Sent = Out.Of(MeleeAttack);
		TestTrue(TEXT("repeat: a new mark is sent with the next repeat (retail's normal mode)"), Sent.Num() == 1 && Near(ReadAttack(Sent[0].Value).Power, .75, .01));
	}
	Scene.Click(Middle(RectOf(Bar->GetToggle(0))));
	Binder->CancelCombatAttack();
	FPersonalNewInterface::TickCombatForTests(Binder);
	TestFalse(TEXT("Auto Repeat off"), HC::State().bAutoRepeat || HC::State().bRepeating);

	// Missile: the accuracy bar; an attack at its accuracy.
	Session.SetCurrentStance(ACEMotion::StanceBowCombat);
	Binder->SyncCombatModeFromServer(MissileMode);
	// The mode change cancels the melee repeat; the server's answer before the first shot (as retail's tests consume it).
	AttackDone();
	HC::SyncWindowsForTests();
	Scene.Paint();
	const TSharedPtr<SPersonalUICombatBar> MBar = SPersonalUICombatBar::FindIn(PersonalUIWindows::Find(HC::CombatId)->GetContent());
	TestTrue(TEXT("missile: the bar with Accuracy"), MBar && MBar->GetPowerBar()->GetRightText() == TEXT("Accuracy"));
	TestFalse(TEXT("missile: retail's combat window stays hidden"), FPersonalNewInterface::IsRetailElementShown(Binder, HC::RetailCombatWindow));
	for (const FCase C : {FCase{.25f, .1}, FCase{0.f, 2.0}})
	{
		HC::SetMark(C.Mark, TEXT("test"));
		Out.Sent.Reset();
		const FIntPoint Mid = Middle(RectOf(MBar->GetHeightButton(HC::Medium)));
		Scene.Press(Mid);
		FPersonalNewInterface::SetCombatChargeStartForTests(Binder, C.Held);
		Scene.Release(Mid);
		FPersonalNewInterface::TickCombatForTests(Binder);
		const float Want = HC::ReleasePower(C.Mark, HC::ChargeAt(C.Held, false), false);
		FPersonalNewInterface::SetCombatChargeStartForTests(Binder, double(Want) + .05);
		FPersonalNewInterface::TickCombatForTests(Binder);
		const TArray<TPair<uint32, TArray<uint8>>> Sent = Out.Of(MissileAttack);
		AddInfo(FString::Printf(TEXT("missile: %d sent (%s), state: charging %d, sent %d, charge %.3f"), Out.Sent.Num(), Out.Sent.Num() ? *FString::Printf(TEXT("0x%04X"), Out.Sent.Last().Key) : TEXT("-"),
			HC::State().bCharging, HC::State().bRequestSent, HC::State().Charge));
		TestTrue(FString::Printf(TEXT("missile, accuracy %.2f held %.1f: one TargetedMissileAttack at %.3f"), C.Mark, C.Held, Want),
			Sent.Num() == 1 && Near(ReadAttack(Sent[0].Value).Power, Want, .03));
		AttackDone();
	}

	// Magic and peace: no bar; retail's window hidden too (the spell bar is not shown with the new interface).
	Binder->SyncCombatModeFromServer(MagicMode);
	HC::SyncWindowsForTests();
	TestFalse(TEXT("magic: no combat bar"), PersonalUIWindows::IsOpen(HC::CombatId) || FPersonalNewInterface::IsRetailElementShown(Binder, HC::RetailCombatWindow));
	Binder->SyncCombatModeFromServer(PeaceMode);
	HC::SyncWindowsForTests();
	TestFalse(TEXT("peace: no combat bar"), PersonalUIWindows::IsOpen(HC::CombatId));

	// Advanced Combat Interface: no bar; while an attack charges, the power bar in the jump meter's window; the charge itself is sent.
	Session.SetCurrentStance(ACEMotion::StanceHandCombat);
	Binder->SyncCombatModeFromServer(MeleeMode);
	Client->SendSetSingleCharacterOption(0x0C, true);
	FPersonalNewInterface::TickCombatForTests(Binder);
	HC::SyncWindowsForTests();
	TestFalse(TEXT("Advanced: no combat bar"), PersonalUIWindows::IsOpen(HC::CombatId) || PersonalUIWindows::IsOpen(HC::JumpId));
	HC::SetMark(.5f, TEXT("test"));
	Out.Sent.Reset();
	Key(EKeys::End, true);
	Binder->PollKeyboardActions(PC);
	FPersonalNewInterface::SetCombatChargeStartForTests(Binder, .3);
	FPersonalNewInterface::TickCombatForTests(Binder);
	HC::SyncWindowsForTests();
	TestTrue(TEXT("Advanced, charging: the power bar (the jump meter's window)"), PersonalUIWindows::IsOpen(HC::JumpId) && !PersonalUIWindows::IsOpen(HC::CombatId));
	TestFalse(TEXT("Advanced: retail's power bar window stays hidden"), FPersonalNewInterface::IsRetailElementShown(Binder, HC::RetailPowerBarWindow));
	FPersonalNewInterface::SetCombatChargeStartForTests(Binder, .3);
	Key(EKeys::End, false);
	Binder->PollKeyboardActions(PC);
	FPersonalNewInterface::TickCombatForTests(Binder);
	{
		const TArray<TPair<uint32, TArray<uint8>>> Sent = Out.Of(MeleeAttack);
		TestTrue(FString::Printf(TEXT("Advanced: the charge is sent, not the mark (%.3f)"), Sent.Num() ? ReadAttack(Sent[0].Value).Power : -1.f),
			Sent.Num() == 1 && Near(ReadAttack(Sent[0].Value).Power, HC::ReleasePower(.5f, HC::ChargeAt(.3, false), true), .05));
	}
	AttackDone();
	Client->SendSetSingleCharacterOption(0x0C, false);
	FPersonalNewInterface::TickCombatForTests(Binder);
	HC::SyncWindowsForTests();
	TestTrue(TEXT("Advanced off: the combat bar again"), PersonalUIWindows::IsOpen(HC::CombatId) && !PersonalUIWindows::IsOpen(HC::JumpId));

	// The jump: the binder's fraction (from the controller) shows the jump meter; retail's power bar window stays hidden.
	Binder->SetJumpChargeFraction(.4f);
	HC::SyncWindowsForTests();
	Scene.Paint();
	const TSharedPtr<SPersonalUIJumpMeter> JM = PersonalUIWindows::IsOpen(HC::JumpId) ? SPersonalUIJumpMeter::FindIn(PersonalUIWindows::Find(HC::JumpId)->GetContent()) : nullptr;
	TestTrue(TEXT("jump held: the jump meter with Height"), JM && JM->GetBar()->GetKind() == SPersonalUICombatPowerBar::EKind::Jump && JM->GetBar()->GetRightText() == TEXT("Height"));
	TestTrue(TEXT("filled to the jump's charge"), JM && FMath::Abs(JM->GetBar()->BrightPx() - FMath::RoundToInt(.4f * float(RectOf(JM->GetBar()).Width()))) <= 1);
	TestFalse(TEXT("retail's jump meter stays hidden"), FPersonalNewInterface::IsRetailElementShown(Binder, HC::RetailPowerBarWindow));
	Binder->SetJumpChargeFraction(0.f);
	HC::SyncWindowsForTests();
	TestFalse(TEXT("jump released: the jump meter goes"), PersonalUIWindows::IsOpen(HC::JumpId));

	// The new interface off: retail's combat bar and jump meter back and working (the hub's tick sees it go off).
	HC::Tick();
	FPersonalNewInterface::SetActive(false);
	HC::Tick();
	TestTrue(TEXT("off: retail's combat window shown again (melee)"), FPersonalNewInterface::IsRetailElementShown(Binder, HC::RetailCombatWindow));
	Binder->SetJumpChargeFraction(.4f);
	TestTrue(TEXT("off: retail's jump meter shows"), FPersonalNewInterface::IsRetailElementShown(Binder, HC::RetailPowerBarWindow));
	Binder->SetJumpChargeFraction(0.f);
	Out.Sent.Reset();
	HC::SetMark(.5f, TEXT("test"));
	FPersonalNewInterface::ClickRetailElement(Binder, TEXT("MediumAttack"));
	FPersonalNewInterface::SetCombatChargeStartForTests(Binder, 2.0);
	FPersonalNewInterface::TickCombatForTests(Binder);
	TestEqual(TEXT("off: retail's own Medium button attacks"), Out.Of(MeleeAttack).Num(), 1);
	AttackDone();
	FPersonalNewInterface::SetActive(true);
	HC::Tick();
	return true;
}

// The combat bar and the jump meter against the palette's references at every step (strict at 100%), the pieces' places, the words
// at the bar's ends and the heights' words centered, and the bar drawn from the picture's two parts at three widths.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudCombatPicturesTest, "ACE.Personal.UI.Hud.CombatPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudCombatPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	namespace HC = PersonalUIHudCombat;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	const TSharedPtr<FJsonObject> Rects = LoadRects(TEXT("hud_rects.json"));
	if (!Rects)
	{
		AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/hud_rects.json) are not on this computer: nothing to compare."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudCombatPictures"));
	SetCharacterForTests(TEXT("test/combatpictures"));
	const FString Out = PictureDir() / TEXT("Hud");
	TArray<FString> Summary = {TEXT("Picture | step | worst rect (px, piece) | pixels outside the text: mean, share > 24")};
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1300.f, Step), Css(700.f, Step));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		const int32 M = Css(24.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		for (const TCHAR* Name : {TEXT("CombatBar_Melee"), TEXT("CombatBar_Missile"), TEXT("JumpMeter")})
		{
			const bool bWhole = PersonalUIWholePicture::At(Step);
			const FRef Ref = LoadRef(Rects, Step, Name);
			FPicture Reference;
			if (!bWhole && (!Ref.bValid || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Name), Reference)))
			{
				AddError(At + TEXT(": no reference for ") + Name);
				continue;
			}
			const bool bJump = FString(Name) == TEXT("JumpMeter");
			const bool bMissile = FString(Name) == TEXT("CombatBar_Missile");
			PersonalUIWindows::CloseAll();
			for (const TCHAR* Id : WindowIds())
			{
				D.SetSaved(Id, nullptr);
			}
			// The reference's state: Medium chosen, Auto Repeat and Auto Target on; the mark at 0.5 (melee) or 0.25 (missile); the jump at 0.62.
			HC::FCombatState S = CombatState(bJump ? PeaceMode : bMissile ? MissileMode : MeleeMode, bMissile ? .25f : .5f);
			if (bJump)
			{
				S.Jump = .62f;
			}
			HC::SetStateForTests(S);
			HC::SyncWindowsForTests();
			const FString Id = bJump ? HC::JumpId : HC::CombatId;
			D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			// Fixes after build 4b: the window ends at the drawn edge; the references' window is the ground inside it.
			const FIntRect WindowRect = D.Rect(Id).Inner(FIntPoint(2 * FMath::Max(1, Css(1.f, Step)), 2 * FMath::Max(1, Css(1.f, Step))));
			const FIntPoint Origin = WindowRect.Min - FIntPoint(M, M);
			const FPicture Client = Crop(Picture, bWhole ? FIntRect(Origin, WindowRect.Max + FIntPoint(M, M)) : FIntRect(Origin, Origin + FIntPoint(Reference.W, Reference.H)));
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Name);
			SavePng(Base + TEXT(".png"), Client);
			if (bWhole)
			{
				// Interface Scale fixes: no palette rectangles at this step: the whole picture against its reference.
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Name, Client, Base);
				continue;
			}
			if (PersonalUIWholePicture::Compared(Step))
			{
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Name, Client, Base);
			}
			SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
			auto Local = [&Origin](const FIntRect& R) { return FIntRect(R.Min - Origin, R.Max - Origin); };
			double Worst = 0.0;
			FString WorstPiece;
			auto Check = [&](const FString& Piece, const FIntRect& C, double X, double Y, double W, double H)
			{
				const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - X), FMath::Abs(C.Min.Y - Y)), FMath::Max(FMath::Abs(C.Width() - W), FMath::Abs(C.Height() - H)));
				if (Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Piece;
				}
				const FString Text = FString::Printf(TEXT("%s: %s %s within 2 px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, Name, *Piece,
					C.Min.X, C.Min.Y, C.Width(), C.Height(), X, Y, W, H);
				TestTrue(Text, Largest <= 2.0);
			};
			Check(TEXT("window"), Local(WindowRect), Ref.WX, Ref.WY, Ref.WW, Ref.WH);
			TArray<FIntRect> Skip;
			for (const FRefPart& P : Ref.Parts)
			{
				if (!P.Text.IsEmpty())
				{
					Skip.Add(P.Px(2));
				}
			}
			// The words: the reference's ink and the client's at the same end (another font engine: within 2 px at 100%).
			auto Word = [&](const FString& Piece, const FRefPart& P, bool bLeftEnd)
			{
				const FIntRect Area = P.Px(2);
				const FIntRect A = InkBox(Reference, Area), B = InkBox(Client, Area);
				const bool bAny = A.Width() > 0 && B.Width() > 0;
				const int32 Diff = !bAny ? 99 : bLeftEnd ? FMath::Abs(A.Min.X - B.Min.X) : FMath::Abs(A.Max.X - B.Max.X);
				const int32 DiffY = !bAny ? 99 : FMath::Abs((A.Min.Y + A.Max.Y) - (B.Min.Y + B.Max.Y)) / 2;
				const FString Text = FString::Printf(TEXT("%s: %s: '%s' at its end (ink %d-%d, reference %d-%d; %d px across, %d down)"), *At, Name, *Piece,
					B.Min.X, B.Max.X, A.Min.X, A.Max.X, Diff, DiffY);
				Summary.Add(Text);
				TestTrue(Text, Diff <= 2 && DiffY <= 2);
			};
			if (bJump)
			{
				const TSharedPtr<SPersonalUIJumpMeter> JM = SPersonalUIJumpMeter::FindIn(PersonalUIWindows::Find(HC::JumpId)->GetContent());
				const TArray<FRefPart> Bars = Ref.Find(TEXT("ac-power ac-power--jump"));
				if (JM && Bars.Num())
				{
					Check(TEXT("jump bar"), Local(RectOf(JM->GetBar())), Bars[0].X, Bars[0].Y, Bars[0].W, Bars[0].H);
					const int32 Fill = JM->GetBar()->BrightPx();
					TestTrue(At + FString::Printf(TEXT(": the jump bar filled to 0.62 (%d px of %d)"), Fill, RectOf(JM->GetBar()).Width()), FMath::Abs(Fill - FMath::RoundToInt(.62 * RectOf(JM->GetBar()).Width())) <= 1);
				}
				for (const FRefPart& P : Ref.Parts)
				{
					if (P.Text == TEXT("Height"))
					{
						Word(TEXT("Height"), P, false);
					}
				}
			}
			else
			{
				const TSharedPtr<SPersonalUICombatBar> Bar = SPersonalUICombatBar::FindIn(PersonalUIWindows::Find(HC::CombatId)->GetContent());
				const TArray<FRefPart> Power = Ref.Parts.FilterByPredicate([](const FRefPart& P) { return P.Cls == TEXT("ac-power"); });
				const TArray<FRefPart> Input = Ref.Find(TEXT("input"));
				const TArray<FRefPart> Gems = Ref.Find(TEXT("ac-gem"));
				const TArray<FRefPart> Buttons = Ref.Find(TEXT("ac-btn"));
				if (Bar && Power.Num())
				{
					Check(TEXT("power bar"), Local(RectOf(Bar->GetPowerBar())), Power[0].X, Power[0].Y, Power[0].W, Power[0].H);
				}
				if (Bar && Input.Num())
				{
					// The mark on the slider at the reference's value (the input's rect is the slider).
					const FIntRect Mk = Bar->GetPowerBar()->MarkRectPx();
					const FIntRect P = RectOf(Bar->GetPowerBar());
					const double V = bMissile ? .25 : .5;
					const double Want = Input[0].X + V * (Input[0].W - 14.0 * Step / 100.0);
					const FString Text = FString::Printf(TEXT("%s: %s: the mark at %.2f (client %d, reference %.2f)"), *At, Name, V, P.Min.X + Mk.Min.X - Origin.X, Want);
					TestTrue(Text, FMath::Abs(P.Min.X + Mk.Min.X - Origin.X - Want) <= 2.0);
					Summary.Add(Text);
				}
				for (int32 N = 0; Bar && N < 3 && Gems.IsValidIndex(N); ++N)
				{
					Check(FString::Printf(TEXT("gem %d"), N), Local(RectOf(Bar->GetToggle(N))), Gems[N].X, Gems[N].Y, Gems[N].W, Gems[N].H);
				}
				const uint32 Heights[3] = {HC::High, HC::Medium, HC::Low};
				for (int32 N = 0; Bar && N < 3 && Buttons.IsValidIndex(N); ++N)
				{
					const FIntRect C = Local(RectOf(Bar->GetHeightButton(Heights[N])));
					Check(FString::Printf(TEXT("%s"), HC::HeightLabel(Heights[N])), C, Buttons[N].X, Buttons[N].Y, Buttons[N].W, Buttons[N].H);
					// The word centered on its button: its ink's middle on the button's middle, and on the reference's ink.
					const FIntRect Ink = InkBox(Client, C), RefInk = InkBox(Reference, Buttons[N].Px(0));
					const FVector2D Mid = FVector2D(Ink.Min + Ink.Max) / 2.0, BMid(Buttons[N].X + Buttons[N].W / 2.0, Buttons[N].Y + Buttons[N].H / 2.0);
					const FVector2D RefMid = FVector2D(RefInk.Min + RefInk.Max) / 2.0;
					const FString Text = FString::Printf(TEXT("%s: %s: '%s' centered on its button (ink middle %.1f,%.1f; button %.1f,%.1f; reference's ink %.1f,%.1f)"), *At, Name,
						HC::HeightLabel(Heights[N]), Mid.X, Mid.Y, BMid.X, BMid.Y, RefMid.X, RefMid.Y);
					Summary.Add(Text);
					// Across on the button's middle (at 80 and 120 on the reference's ink: the button's own frame reaches into the measured box
					// there); down on the reference's (the capitals' rule; descenders hang below).
					TestTrue(Text, Ink.Width() > 0 && FMath::Abs(Mid.X - (Step == 100 ? BMid.X : RefMid.X)) <= 1.25 && FMath::Abs(Mid.Y - RefMid.Y) <= 1.25);
				}
				for (const FRefPart& P : Ref.Parts)
				{
					if (P.Text == TEXT("Speed"))
					{
						Word(TEXT("Speed"), P, true);
					}
					else if (P.Text == TEXT("Power") || P.Text == TEXT("Accuracy"))
					{
						Word(P.Text, P, false);
					}
				}
			}
			const FCompare Cmp = ComparePixels(Client, Reference, Skip);
			Summary.Add(FString::Printf(TEXT("%s | %d | %.2f (%s) | %.2f, %.2f%%"), Name, Step, Worst, *WorstPiece, Cmp.Mean, Cmp.Share * 100.0));
			AddInfo(Summary.Last());
			TestTrue(FString::Printf(TEXT("%s: %s: pixels match the reference (mean %.2f, share > 24 %.2f%%)"), *At, Name, Cmp.Mean, Cmp.Share * 100.0), Cmp.Mean <= 1.5 && Cmp.Share <= 0.01);
		}

		// The power bar at three widths (560, 860, 1170; HUD sizes, 2026-11-29): every column of its middle row is the picture's own (the full one up to the
		// mark's middle, the empty one after, then the picture's right pad), outside the mark and the words.
		{
			FPicture Full, Empty;
			const bool bTex = LoadPng(PersonalUITestTextures::Png(TEXT("power_bar_full"), Step), Full)
				&& LoadPng(PersonalUITestTextures::Png(TEXT("power_bar_empty"), Step), Empty);
			TestTrue(At + TEXT(": the power bar pictures"), bTex);
			for (const float Width : {560.f, 860.f, 1170.f})
			{
				PersonalUIWindows::CloseAll();
				D.SetSaved(HC::CombatId, nullptr);
				HC::SetStateForTests(CombatState(MeleeMode, .3f));
				HC::SyncWindowsForTests();
				HC::SetWidthCss(Width);
				D.MoveTo(HC::CombatId, FIntPoint(Css(50.f, Step), Css(100.f, Step)));
				Render(Root, Screen);
				const FPicture P = Render(Root, Screen);
				const TSharedPtr<SPersonalUICombatBar> Bar = SPersonalUICombatBar::FindIn(PersonalUIWindows::Find(HC::CombatId)->GetContent());
				const FIntRect B = RectOf(Bar->GetPowerBar());
				const FIntRect Mk = Bar->GetPowerBar()->MarkRectPx();
				const int32 Bright = Bar->GetPowerBar()->BrightPx();
				const int32 Pad = FPersonalUIStyle::Get().PadPx(TEXT("power_bar_full"));
				const int32 Row = B.Height() / 2;
				const int32 Y = B.Min.Y + Row;
				// The words' boxes as the bar lays them out: a mark's width in from each end (2026-11-30), the right one as wide as its word needs.
				const HC::FLayout L = HC::Layout(Width, HC::RightWordCss(MeleeMode));
				const int32 LeftMin = Css(L.LeftWord.X - L.Bar.X, Step), LeftMax = Css(L.LeftWord.Right() - L.Bar.X, Step);
				const int32 RightMax = B.Width() - Css(L.Bar.Right() - L.RightWord.Right(), Step), RightMin = RightMax - Css(L.RightWord.W, Step);
				int32 Worst = 0, WorstAt = -1, Count = 0;
				for (int32 X = 0; bTex && X < B.Width() + Pad - 1; ++X)
				{
					// The mark with its picture's pad (its shadow), and the two words' boxes.
					const int32 MarkPad = FPersonalUIStyle::Get().PadPx(TEXT("power_marker")) + 1;
					if ((X >= Mk.Min.X - MarkPad && X < Mk.Max.X + MarkPad) || (X >= LeftMin && X < LeftMax) || (X >= RightMin && X < RightMax))
					{
						continue;
					}
					// The bar's columns from the picture's left (past its pad), then its right pad.
					const FPicture& Tex = X < Bright ? Full : Empty;
					const int32 Src = X < B.Width() ? Pad + X : Tex.W - Pad + (X - B.Width());
					const FColor T = Tex.At(Src, Pad + Row), C = P.At(B.Min.X + X, Y);
					if (T.A < 250)
					{
						continue;
					}
					const int32 Diff = FMath::Max3(FMath::Abs(T.R - C.R), FMath::Abs(T.G - C.G), FMath::Abs(T.B - C.B));
					++Count;
					if (Diff > Worst)
					{
						Worst = Diff;
						WorstAt = X;
					}
				}
				const FString Text = FString::Printf(TEXT("%s: power bar at width %.0f (%d px): %d columns are the picture's own (largest difference %d at column %d)"),
					*At, Width, B.Width(), Count, Worst, WorstAt);
				TestTrue(Text, Count > 0 && Worst <= 6);
				AddInfo(Text);
				Summary.Add(Text);
				SavePng(Out / FString::Printf(TEXT("%d/CombatBar_width_%d.png"), Step, int32(Width)), Crop(P, FIntRect(D.Rect(HC::CombatId).Min - FIntPoint(Css(8.f, Step), Css(8.f, Step)), D.Rect(HC::CombatId).Max + FIntPoint(Css(8.f, Step), Css(8.f, Step)))));
			}
			HC::SetWidthCss(HC::MinWidthCss);
		}

		// The jump meter at 560, 860 and 1170: the jump bar (the window less 20) drawn column by column from jump_bar_full up to the charge
		// and jump_bar_empty after it, then the picture's right end (its pad), outside the word Height. The Advanced power bar in the same
		// window at the same widths (2026-11-29: its pictures are 1150 inside): every column the picture's own, no stretch.
		{
			FPicture Full, Empty, PFull;
			const bool bTex = LoadPng(PersonalUITestTextures::Png(TEXT("jump_bar_full"), Step), Full)
				&& LoadPng(PersonalUITestTextures::Png(TEXT("jump_bar_empty"), Step), Empty)
				&& LoadPng(PersonalUITestTextures::Png(TEXT("power_bar_full"), Step), PFull);
			TestTrue(At + TEXT(": the jump bar pictures"), bTex);
			for (const float Width : {560.f, 860.f, 1170.f})
			{
				PersonalUIWindows::CloseAll();
				D.SetSaved(HC::JumpId, nullptr);
				HC::FCombatState J = CombatState(PeaceMode);
				J.Jump = .62f;
				HC::SetStateForTests(J);
				HC::SetJumpWidthCss(Width);
				HC::SyncWindowsForTests();
				D.MoveTo(HC::JumpId, FIntPoint(Css(20.f, Step), Css(100.f, Step)));
				Render(Root, Screen);
				const FPicture P = Render(Root, Screen);
				const TSharedPtr<SPersonalUIJumpMeter> JM = SPersonalUIJumpMeter::FindIn(PersonalUIWindows::Find(HC::JumpId)->GetContent());
				const FIntRect B = RectOf(JM->GetBar());
				// Fixes after build 4b: the ground (the window less the drawn edge).
				const FIntRect Win = D.Rect(HC::JumpId).Inner(FIntPoint(2 * FMath::Max(1, Css(1.f, Step)), 2 * FMath::Max(1, Css(1.f, Step))));
				TestEqual(At + FString::Printf(TEXT(": jump meter %.0f: the window"), Width), Win.Width(), Css(Width - 6.f, Step) + 2 * Css(3.f, Step));
				// The window less 20 (a pixel less at the widest where rounding would make it wider than its pictures).
				const int32 Want = FMath::Min(Win.Width() - 2 * Css(10.f, Step), Full.W - 2 * FPersonalUIStyle::Get().PadPx(TEXT("jump_bar_full")));
				TestEqual(At + FString::Printf(TEXT(": jump meter %.0f: the bar the window less 20"), Width), B.Width(), Want);
				const int32 Bright = JM->GetBar()->BrightPx();
				const int32 Pad = FPersonalUIStyle::Get().PadPx(TEXT("jump_bar_full"));
				const int32 Row = B.Height() / 2;
				const int32 Y = B.Min.Y + Row;
				const int32 WordW = Css(64.f, Step);
				int32 Worst = 0, WorstAt = -1, Count = 0;
				for (int32 X = 0; bTex && X < B.Width() + Pad - 1; ++X)
				{
					if (X >= B.Width() - WordW && X < B.Width())
					{
						continue;
					}
					const FPicture& Tex = X < Bright ? Full : Empty;
					const int32 Src = X < B.Width() ? Pad + X : Tex.W - Pad + (X - B.Width());
					const FColor T = Tex.At(Src, Pad + Row), C = P.At(B.Min.X + X, Y);
					if (T.A < 250)
					{
						continue;
					}
					const int32 Diff = FMath::Max3(FMath::Abs(T.R - C.R), FMath::Abs(T.G - C.G), FMath::Abs(T.B - C.B));
					++Count;
					if (Diff > Worst)
					{
						Worst = Diff;
						WorstAt = X;
					}
				}
				const FString Text = FString::Printf(TEXT("%s: jump bar at width %.0f (%d px): %d columns are the picture's own (largest difference %d at column %d)"),
					*At, Width, B.Width(), Count, Worst, WorstAt);
				TestTrue(Text, Count > B.Width() / 2 && Worst <= 6);
				AddInfo(Text);
				Summary.Add(Text);
				SavePng(Out / FString::Printf(TEXT("%d/JumpMeter_width_%d.png"), Step, int32(Width)), Crop(P, FIntRect(Win.Min - FIntPoint(Css(8.f, Step), Css(8.f, Step)), Win.Max + FIntPoint(Css(8.f, Step), Css(8.f, Step)))));
				// The Advanced power bar here: full (the charge at 1), its right end's columns the picture's last ones at the bar's end.
				HC::FCombatState A = CombatState(MeleeMode);
				A.bAdvanced = true;
				A.bCharging = true;
				A.Charge = 1.f;
				HC::SetStateForTests(A);
				HC::SyncWindowsForTests();
				Render(Root, Screen);
				const FPicture PA = Render(Root, Screen);
				const TSharedPtr<SPersonalUIJumpMeter> JA = SPersonalUIJumpMeter::FindIn(PersonalUIWindows::Find(HC::JumpId)->GetContent());
				const FIntRect BA = RectOf(JA->GetBar());
				const int32 PPad = FPersonalUIStyle::Get().PadPx(TEXT("power_bar_full"));
				const int32 RowA = BA.Height() / 2;
				// Column by column (the word Power left out): the bar's columns are the picture's own from its left, then its right end (the pad).
				int32 WorstA = 0, WorstAtA = -1, CountA = 0;
				for (int32 X = 0; bTex && X < BA.Width() + PPad - 1; ++X)
				{
					if (X >= BA.Width() - WordW && X < BA.Width())
					{
						continue;
					}
					const int32 Src = X < BA.Width() ? PPad + X : PFull.W - PPad + (X - BA.Width());
					const FColor T = PFull.At(Src, PPad + RowA), C = PA.At(BA.Min.X + X, BA.Min.Y + RowA);
					if (T.A < 250)
					{
						continue;
					}
					const int32 Diff = FMath::Max3(FMath::Abs(T.R - C.R), FMath::Abs(T.G - C.G), FMath::Abs(T.B - C.B));
					++CountA;
					if (Diff > WorstA)
					{
						WorstA = Diff;
						WorstAtA = X;
					}
				}
				const FString TextA = FString::Printf(TEXT("%s: the Advanced power bar at width %.0f (%d px, its picture %d inside): %d columns are the picture's own (largest difference %d at column %d)"),
					*At, Width, BA.Width(), PFull.W - 2 * PPad, CountA, WorstA, WorstAtA);
				// As wide as the jump bar: the window less 20, a pixel less at the widest where rounding would make it wider than its pictures.
				TestTrue(TextA, BA.Width() == FMath::Min(Win.Width() - 2 * Css(10.f, Step), PFull.W - 2 * PPad) && CountA > BA.Width() / 2 && WorstA <= 6);
				Summary.Add(TextA);
				SavePng(Out / FString::Printf(TEXT("%d/JumpMeter_Advanced_width_%d.png"), Step, int32(Width)), Crop(PA, FIntRect(Win.Min - FIntPoint(Css(8.f, Step), Css(8.f, Step)), Win.Max + FIntPoint(Css(8.f, Step), Css(8.f, Step)))));
			}
			HC::SetJumpWidthCss(HC::JumpWidthCss);
		}
	}
	FFileHelper::SaveStringToFile(FString::Join(Summary, TEXT("\n")), *(Out / TEXT("CombatSummary.txt")));
	return true;
}

// Automation build 3 step A (gvbz, 2026-12-06): a right click on a row of both effects lists, routed as Slate routes it (the preview from
// the window down, then the bubble from the row up; the release to the widget that took the mouse, else along the path under the
// pointer), opens the menu with Examine; Examine opens the spell's examine window. Before: the row took the right press and the release
// and the menu never opened. The description's lines on the frame of a change of the selected spell (made in that frame's tick, inside
// its paint): each line's drawn text inside the box, short and long spells in turn, on that frame and the next.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudEffectsStepATest, "ACE.Personal.UI.Hud.EffectsStepA",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudEffectsStepATest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	using namespace PersonalUIHud;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudEffectsStepA"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	D.SetScreen(FIntPoint(1400, 900), 100);
	SetCharacterForTests(TEXT("test/effects-a"));
	TArray<int32> Examined;
	PersonalUISpells::FEnv SpellEnv;
	SpellEnv.Examine = [&Examined](int32 Id) { Examined.Add(Id); return true; };
	PersonalUISpells::SetEnvForTests(&SpellEnv);
	ON_SCOPE_EXIT { PersonalUISpells::SetEnvForTests(nullptr); };
	FHitScene Scene(DeskRoot(), FIntPoint(1400, 900));
	// A right press and release at a point, as Slate routes them.
	auto RightClick = [&Scene](FIntPoint P)
	{
		Scene.Paint();
		const FVector2D At = FVector2D(P) + FVector2D(0.5, 0.5);
		const TArray<FWidgetAndPointer> Path = Scene.Grid.GetBubblePath(At, 0.f, false);
		const FPointerEvent Down(0, At, At, TSet<FKey>({EKeys::RightMouseButton}), EKeys::RightMouseButton, 0.f, FModifierKeysState());
		const FPointerEvent Up(0, At, At, TSet<FKey>(), EKeys::RightMouseButton, 0.f, FModifierKeysState());
		TSharedPtr<SWidget> Captor;
		bool bTaken = false;
		for (const FWidgetAndPointer& Each : Path)
		{
			if (FHitScene::IsWindowWidget(Each.Widget.Get()))
			{
				continue;
			}
			const FReply R = Each.Widget->OnPreviewMouseButtonDown(Each.Geometry, Down);
			if (R.IsEventHandled())
			{
				Captor = R.GetMouseCaptor();
				bTaken = true;
				break;
			}
		}
		for (int32 I = Path.Num() - 1; I >= 0 && !bTaken; --I)
		{
			if (FHitScene::IsWindowWidget(Path[I].Widget.Get()))
			{
				continue;
			}
			const FReply R = Path[I].Widget->OnMouseButtonDown(Path[I].Geometry, Down);
			if (R.IsEventHandled())
			{
				Captor = R.GetMouseCaptor();
				bTaken = true;
			}
		}
		if (Captor)
		{
			for (const FWidgetAndPointer& Each : Path)
			{
				if (Each.Widget == Captor)
				{
					Captor->OnMouseButtonUp(Each.Geometry, Up);
					break;
				}
			}
		}
		else
		{
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				if (!FHitScene::IsWindowWidget(Path[I].Widget.Get()) && Path[I].Widget->OnMouseButtonUp(Path[I].Geometry, Up).IsEventHandled())
				{
					break;
				}
			}
		}
		Scene.Paint();
	};
	for (const bool bBeneficial : {true, false})
	{
		const FString L = bBeneficial ? TEXT("beneficial: ") : TEXT("harmful: ");
		SetRefSpells(FPlatformTime::Seconds(), bBeneficial);
		ToggleEffects(bBeneficial ? EEffects::Beneficial : EEffects::Harmful, TEXT("test"));
		Scene.Paint();
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(EffectsId);
		const TSharedPtr<SPersonalUIEffects> E = Frame ? SPersonalUIEffects::FindIn(Frame->GetContent()) : nullptr;
		if (!TestTrue(L + TEXT("the list's window"), E.IsValid() && E->GetRows().Num() > 4))
		{
			return false;
		}
		TestEqual(L + TEXT("its title"), FString(D.FindSpec(EffectsId)->Title), FString(bBeneficial ? TEXT("Beneficial Spells in Effect") : TEXT("Harmful Spells in Effect")));
		Examined.Reset();
		const int32 RowSpell = E->GetRows()[3].SpellId;
		RightClick(Middle(RectOf(E->GetRow(3))));
		const TSharedPtr<SPersonalUIMenu> Menu = E->GetMenu();
		TestTrue(L + TEXT("a right click on a row opens its menu: Examine"), Menu.IsValid() && Menu->GetItems().Num() == 1 && Menu->GetItems()[0].Text == TEXT("Examine"));
		TestEqual(L + TEXT("the row is selected"), SelectedSpell(), RowSpell);
		if (Menu)
		{
			Menu->Pick(0);
		}
		TestEqual(L + TEXT("Examine opens the spell's examine window"), Examined, TArray<int32>({RowSpell}));
		if (E->GetMenuAnchor())
		{
			E->GetMenuAnchor()->Close();
		}
		CloseEffects(TEXT("test"));
	}
	// The description on the frame of a change: the long spell (two lines) and a short one in turn.
	SetRefSpells(FPlatformTime::Seconds(), true);
	ToggleEffects(EEffects::Beneficial, TEXT("test"));
	Scene.Paint();
	const TSharedPtr<SPersonalUIEffects> E = SPersonalUIEffects::FindIn(PersonalUIWindows::Find(EffectsId)->GetContent());
	if (!TestTrue(TEXT("the window"), E.IsValid()))
	{
		return false;
	}
	// Every text of a piece, its drawn width at its paint place, against the box (12 to 328 inside the window's inside, at 100%).
	TArray<FString> Widths;
	auto Check = [this, &E, &Widths](const FString& What)
	{
		const FGeometry& CG = E->GetCanvas()->GetPaintSpaceGeometry();
		// Long check fixes: the window as wide as the examine window, the box 12 to 348.
		const float BoxL = CG.GetAbsolutePosition().X + 12.f, BoxR = CG.GetAbsolutePosition().X + PersonalUIHud::EffectsInsideWidthCss - 12.f;
		int32 Widest = 0, Texts = 0;
		bool bInside = true;
		TFunction<void(const TSharedRef<SWidget>&)> Walk = [&](const TSharedRef<SWidget>& W)
		{
			if (W->GetType() == FName(TEXT("STextBlock")))
			{
				const STextBlock& T = static_cast<const STextBlock&>(W.Get());
				const int32 Drawn = PersonalUIText::DrawnWidthPx(T.GetText().ToString(), T.GetFont(), 100);
				const float Left = W->GetPaintSpaceGeometry().GetAbsolutePosition().X;
				Widest = FMath::Max(Widest, Drawn);
				bInside &= Left >= BoxL - .5f && Left + Drawn <= BoxR + .5f;
				++Texts;
			}
			FChildren* C = W->GetChildren();
			for (int32 I = 0; C && I < C->Num(); ++I)
			{
				Walk(C->GetChildAt(I));
			}
		};
		for (const TSharedPtr<SWidget>& Piece : {E->GetNameBox(), E->GetTextBox()})
		{
			if (Piece)
			{
				Walk(Piece.ToSharedRef());
			}
		}
		Widths.Add(FString::Printf(TEXT("%s: widest %d of %d"), *What, Widest, FMath::RoundToInt(BoxR - BoxL)));
		TestTrue(What + TEXT(": the name and the text drawn"), Texts >= 2);
		TestTrue(What + TEXT(": every line inside the box"), bInside);
	};
	const int32 Long = E->GetRows().IndexOfByPredicate([](const FEffectRow& R) { return R.SpellId == 1011; });
	const int32 Short = Long == 0 ? 1 : 0;
	for (int32 Turn = 0; Turn < 4; ++Turn)
	{
		const bool bLong = Turn % 2 == 0;
		const FString What = FString::Printf(TEXT("change %d (%s)"), Turn + 1, bLong ? TEXT("long") : TEXT("short"));
		SelectSpell(E->GetRows()[bLong ? Long : Short].SpellId, TEXT("test"));
		// One frame: the measure, then the paint whose tick makes the new pieces.
		Scene.PaintOnce();
		Check(What + TEXT(", its frame"));
		Scene.PaintOnce();
		Check(What + TEXT(", the next frame"));
	}
	// A name wider than the box (the run's Incantation of Creature Enchantment Mastery Self: 354 px in 316): two lines inside the box,
	// the text under it two lines at most (the box keeps its height).
	SetSpellTextForTests([](int32 Id, FString& Name, FString& Description)
	{
		Name = Id == 1000 ? TEXT("Incantation of Creature Enchantment Mastery Self Incantation") : FString::Printf(TEXT("Spell %d"), Id);
		Description = TEXT("Increases the caster's Creature Enchantment skill by 40 points. Additional spells can be layered over this one; the strongest counts.");
		return true;
	});
	// Another spell first (the last turn may have left this one selected).
	SelectSpell(1011, TEXT("test"));
	Scene.PaintOnce();
	SelectSpell(1000, TEXT("test"));
	Scene.PaintOnce();
	Check(TEXT("a long name, its frame"));
	Scene.PaintOnce();
	Check(TEXT("a long name, the next frame"));
	auto Count = [](const TSharedPtr<SWidget>& Piece)
	{
		int32 N = 0;
		TFunction<void(const TSharedRef<SWidget>&)> Walk = [&](const TSharedRef<SWidget>& W)
		{
			N += W->GetType() == FName(TEXT("STextBlock")) ? 1 : 0;
			FChildren* C = W->GetChildren();
			for (int32 I = 0; C && I < C->Num(); ++I)
			{
				Walk(C->GetChildAt(I));
			}
		};
		if (Piece)
		{
			Walk(Piece.ToSharedRef());
		}
		return N;
	};
	TestEqual(TEXT("the long name in two lines"), Count(E->GetNameBox()), 2);
	TestTrue(TEXT("the text under it in two lines at most, the last cut"), Count(E->GetTextBox()) == 2);
	const FIntRect NameRect = RectOf(E->GetNameBox()), TextRect = RectOf(E->GetTextBox());
	TestTrue(TEXT("the text under the name, inside the window's inside"), TextRect.Min.Y >= NameRect.Max.Y && TextRect.Max.Y <= RectOf(E->GetCanvas()).Max.Y);
	AddInfo(FString::Join(Widths, TEXT("; ")));
	CloseEffects(TEXT("test"));
	return true;
}

// Automation build 3 step A, pictures at each test step (-RenderOffscreen): the effects window's row menu (Examine), on the beneficial and on the
// harmful list, opened as a right click on the fourth row opens it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudEffectsStepAPicturesTest, "ACE.Personal.UI.Hud.EffectsStepAPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudEffectsStepAPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	using namespace PersonalUIHud;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudEffectsStepAPictures"));
	SetCharacterForTests(TEXT("test/pictures-a"));
	const FString Out = PictureDir() / TEXT("Auto3A");
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const double Now = 50000.0;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
	PersonalUIScale::SetTestStep(Step);
	const FIntPoint Screen(Css(1000.f, Step), Css(1000.f, Step));
	D.SetScreen(Screen, Step);
	D.Options = FPersonalUIDeskOptions();
	const int32 M = Css(24.f, Step);
	const TSharedRef<SWidget> Root = SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
		+ SOverlay::Slot()[DeskRoot()];
	for (const bool bBeneficial : {true, false})
	{
		const TCHAR* Name = bBeneficial ? TEXT("Auto3A_Effects_Menu_Beneficial") : TEXT("Auto3A_Effects_Menu_Harmful");
		PersonalUIWindows::CloseAll();
		CloseEffects(TEXT("test"));
		D.SetSaved(EffectsId, nullptr);
		SetRefSpells(Now, bBeneficial);
		SelectSpell(0, TEXT("test"));
		const EEffects List = bBeneficial ? EEffects::Beneficial : EEffects::Harmful;
		ToggleEffects(List, TEXT("test"));
		PersonalUIWindows::Open(*D.FindSpec(EffectsId), SNew(SPersonalUIEffects).List(List).Now(Now).ForceThumbCss(FVector2D(6.0, 150.0)));
		D.MoveTo(EffectsId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
		Render(Root, Screen);
		const TSharedPtr<SPersonalUIEffects> E = SPersonalUIEffects::FindIn(PersonalUIWindows::Find(EffectsId)->GetContent());
		if (!TestTrue(FString::Printf(TEXT("%s: the window"), Name), E.IsValid() && E->GetRows().Num() > 3))
		{
			continue;
		}
		const FIntRect Row = RectOf(E->GetRow(3));
		TestTrue(FString::Printf(TEXT("%s: the menu opens"), Name), E->OpenRowMenu(E->GetRows()[3].SpellId, FVector2D(Row.Min.X + Css(60.f, Step), Row.Min.Y + Row.Height() / 2)));
		Render(Root, Screen);
		const FPicture Picture = Render(Root, Screen);
		const FIntRect WindowRect = D.Rect(EffectsId);
		FIntRect Area(WindowRect.Min - FIntPoint(M, M), WindowRect.Max + FIntPoint(M, M));
		if (const TSharedPtr<SPersonalUIMenu> Menu = E->GetMenu(); TestTrue(FString::Printf(TEXT("%s: Examine alone"), Name), Menu && Menu->GetItems().Num() == 1))
		{
			const FIntRect MenuRect = RectOf(Menu);
			Area.Max = FIntPoint(FMath::Max(Area.Max.X, MenuRect.Max.X + M), FMath::Max(Area.Max.Y, MenuRect.Max.Y + M));
		}
		SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Crop(Picture, Area));
		if (E->GetMenuAnchor())
		{
			E->GetMenuAnchor()->Close();
		}
	}
	}
	CloseEffects(TEXT("test"));
	PersonalUIScale::SetTestStep(0);
	return true;
}

// Automation build B tabs, pictures at each test step (-RenderOffscreen): the effects window's two lists with the times in whole minutes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHudAutoBTabsPicturesTest, "ACE.Personal.UI.Hud.AutoBTabsPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHudAutoBTabsPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHudTests;
	using namespace PersonalUIHud;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FHudFixture Fixture(TEXT("PersonalUIHudAutoBTabsPictures"));
	SetCharacterForTests(TEXT("test/pictures-tabs"));
	const FString Out = PictureDir() / TEXT("AutoBTabs");
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const double Now = 50000.0;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1000.f, Step), Css(1000.f, Step));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		const int32 M = Css(24.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		for (const bool bBeneficial : {true, false})
		{
			const TCHAR* Name = bBeneficial ? TEXT("AutoBTabs_Effects_Beneficial") : TEXT("AutoBTabs_Effects_Harmful");
			PersonalUIWindows::CloseAll();
			CloseEffects(TEXT("test"));
			D.SetSaved(EffectsId, nullptr);
			SetRefSpells(Now, bBeneficial);
			SelectSpell(0, TEXT("test"));
			const EEffects List = bBeneficial ? EEffects::Beneficial : EEffects::Harmful;
			ToggleEffects(List, TEXT("test"));
			PersonalUIWindows::Open(*D.FindSpec(EffectsId), SNew(SPersonalUIEffects).List(List).Now(Now).ForceThumbCss(FVector2D(6.0, 150.0)));
			D.MoveTo(EffectsId, FIntPoint(Css(100.f, Step), Css(100.f, Step)));
			Render(Root, Screen);
			const TSharedPtr<SPersonalUIEffects> E = SPersonalUIEffects::FindIn(PersonalUIWindows::Find(EffectsId)->GetContent());
			if (!TestTrue(FString::Printf(TEXT("%s: the window"), Name), E.IsValid() && E->GetRows().Num() > 3))
			{
				continue;
			}
			bool bMinutes = true;
			TArray<FString> Texts;
			for (const FEffectRow& R : E->GetRows())
			{
				const FString T = R.Time.IsEmpty() ? FString() : E->TimeTextOf(R.SpellId).ToString();
				bMinutes &= !T.Contains(TEXT(":"));
				Texts.AddUnique(T);
			}
			TestTrue(FString::Printf(TEXT("%s: whole minutes only (no seconds)"), Name), bMinutes);
			if (Step == 100)
			{
				AddInfo(FString::Printf(TEXT("%s: %s"), Name, *FString::Join(Texts, TEXT(", "))));
			}
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const FIntRect WindowRect = D.Rect(EffectsId);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Crop(Picture, FIntRect(WindowRect.Min - FIntPoint(M, M), WindowRect.Max + FIntPoint(M, M))));
		}
		CloseEffects(TEXT("test"));
	}
	return true;
}

#endif
