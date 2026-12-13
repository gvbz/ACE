#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestTextures.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "Brushes/SlateColorBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Layout/Geometry.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SVirtualWindow.h"
#include "ACEInputBindings.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIControlsTest.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUITableHead.h"
#include "Personal/UI/PersonalUIWindowTest.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"

namespace PersonalUIControlsTests
{
	using PersonalUISizes::ESize;
	using ELook = EPersonalUIPressLook;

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

	/** Offscreen, as the stage B1 picture tests draw. */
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

	/** On the reference's ground (#303034), at the step, from the top left. */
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

	struct FInk
	{
		int32 MinX = MAX_int32, MaxX = MIN_int32, MinY = MAX_int32, MaxY = MIN_int32, Count = 0;
		double CenterX() const { return (MinX + MaxX + 1) / 2.0; }
		double CenterY() const { return (MinY + MaxY + 1) / 2.0; }
	};

	/** Lit pixels: where two pictures differ by more than 32 in a channel (alpha too, for textures), inside an area. */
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

	bool RefRect(const TSharedPtr<FJsonObject>& Board, const FString& Key, FIntRect& Out, double Rect[4])
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Board || !Board->TryGetArrayField(Key, Values) || Values->Num() != 4)
		{
			return false;
		}
		for (int32 I = 0; I < 4; ++I)
		{
			Rect[I] = (*Values)[I]->AsNumber();
		}
		Out = FIntRect(FMath::FloorToInt(Rect[0]), FMath::FloorToInt(Rect[1]), FMath::CeilToInt(Rect[0] + Rect[2]), FMath::CeilToInt(Rect[1] + Rect[3]));
		return true;
	}

	/** The mouse as Slate sends it to a piece at 10,10 of a given size (see PersonalUIButtonStatesTests). */
	struct FMouse
	{
		TSharedRef<SPersonalUIPressable> Piece;
		FGeometry Geometry;
		FVector2D On;
		FVector2D Off = FVector2D(3000.0, 3000.0);
		bool bOn = false;

		FMouse(const TSharedRef<SPersonalUIPressable>& InPiece, FVector2f Size = FVector2f(100.f, 40.f))
			: Piece(InPiece)
			, Geometry(FGeometry::MakeRoot(Size, FSlateLayoutTransform(FVector2f(10.f, 10.f))))
			, On(10.0 + Size.X / 2.0, 10.0 + Size.Y / 2.0)
		{
		}

		FPointerEvent Event(FKey Button, FVector2D At) const
		{
			TSet<FKey> Pressed;
			if (Button.IsValid())
			{
				Pressed.Add(Button);
			}
			return FPointerEvent(0, At, At, Pressed, Button, 0.f, FModifierKeysState());
		}
		FPointerEvent Event(FKey Button) const { return Event(Button, bOn ? On : Off); }
		void MoveOn()
		{
			bOn = true;
			Piece->OnMouseEnter(Geometry, Event(EKeys::Invalid));
			Piece->OnMouseMove(Geometry, Event(EKeys::Invalid));
		}
		void MoveOff()
		{
			bOn = false;
			if (Piece->GetPress().IsHeld())
			{
				Piece->OnMouseMove(Geometry, Event(EKeys::Invalid));
			}
			Piece->OnMouseLeave(Event(EKeys::Invalid));
		}
		void Down() { Piece->OnMouseButtonDown(Geometry, Event(EKeys::LeftMouseButton)); }
		void Up() { Piece->OnMouseButtonUp(Geometry, Event(EKeys::LeftMouseButton)); }
		void Click() { MoveOn(); Down(); Up(); }
		void PressMoveOffRelease() { MoveOn(); Down(); MoveOff(); Up(); }
	};
}

// The B2_States board at every step against the palette's pictures (the rows built so far), the gem symbols centered on their
// gems, and the × centered in the close button.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIControlsPicturesTest, "ACE.Personal.UI.Controls.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIControlsPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIControlsTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIControls::SetListInPlaceForTests(true);
	ON_SCOPE_EXIT
	{
		PersonalUIControls::SetListInPlaceForTests(false);
		PersonalUIScale::SetTestStep(0);
	};
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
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
	Summary.Add(TEXT("B2_States, the rows built in this stage | layout: largest difference (px) and the piece | pixels outside text: mean difference, share > 24"));

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		const float K = Step / 100.f;
		TArray<PersonalUIControlBoard::FPiece> Pieces;
		const TSharedRef<SWidget> Board = PersonalUIControlBoard::Make(48.f, true, &Pieces);
		const FIntPoint Size = PersonalUIControlBoard::SizePx(48.f);
		const FPicture Client = Render(OnGround(Board), Size);
		TestTrue(FString::Printf(TEXT("B2_States at %d%% saved"), Step), SavePng(Out / FString::Printf(TEXT("%d/B2_States.png"), Step), Client));

		PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, TEXT("B2_States"), Client, Out / FString::Printf(TEXT("%d/B2_States"), Step));
		if (PersonalUIWholePicture::At(Step))
		{
			// Plan 48 fixes: no palette rectangles at this step.
			continue;
		}
		FPicture Reference;
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		const TSharedPtr<FJsonObject>* BoardObject = nullptr;
		if (!bReferences || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/B2_States.png"), Step), Reference)
			|| !Rects->TryGetObjectField(FString::FromInt(Step), StepObject) || !(*StepObject)->TryGetObjectField(TEXT("B2_States"), BoardObject))
		{
			continue;
		}
		// Pair: reference left, client right.
		{
			FPicture Pair;
			const int32 Gap = 16;
			Pair.W = Reference.W + Gap + Client.W;
			Pair.H = FMath::Max(Reference.H, Client.H);
			Pair.Pixels.Init(FColor(16, 16, 18, 255), Pair.W * Pair.H);
			for (int32 Y = 0; Y < Reference.H; ++Y) for (int32 X = 0; X < Reference.W; ++X) Pair.Pixels[Y * Pair.W + X] = Reference.At(X, Y);
			for (int32 Y = 0; Y < Client.H; ++Y) for (int32 X = 0; X < Client.W; ++X) Pair.Pixels[Y * Pair.W + Reference.W + Gap + X] = Client.At(X, Y);
			SavePng(Out / FString::Printf(TEXT("%d/B2_States_pair.png"), Step), Pair);
		}
		TestTrue(FString::Printf(TEXT("B2_States at %d%%: canvas %dx%d against the reference's %dx%d within 1 px"), Step, Client.W, Client.H, Reference.W, Reference.H),
			FMath::Abs(Client.W - Reference.W) <= 1 && FMath::Abs(Client.H - Reference.H) <= 1);

		// Layout: each piece against rects.json within 2 px; the text areas, left out of the pixel comparison.
		double Worst = 0;
		FString WorstPiece;
		TArray<FIntRect> TextAreas;
		auto Grow = [](const FIntRect& R, int32 By) { return FIntRect(R.Min - FIntPoint(By, By), R.Max + FIntPoint(By, By)); };
		for (const PersonalUIControlBoard::FPiece& Piece : Pieces)
		{
			FIntRect Ref;
			double R[4];
			if (!TestTrue(FString::Printf(TEXT("rects.json has %s at %d%%"), *Piece.Name, Step), RefRect(*BoardObject, Piece.Name, Ref, R)))
			{
				continue;
			}
			const FIntRect C = RectOf(Piece.Widget);
			const double D[] = {C.Min.X - R[0], C.Min.Y - R[1], C.Width() - R[2], C.Height() - R[3]};
			for (const double V : D)
			{
				if (FMath::Abs(V) > Worst)
				{
					Worst = FMath::Abs(V);
					WorstPiece = Piece.Name;
				}
			}
			TestTrue(FString::Printf(TEXT("B2_States at %d%%: %s within 2 px (client %d,%d %dx%d, reference %.1f,%.1f %.1fx%.1f)"), Step, *Piece.Name,
				C.Min.X, C.Min.Y, C.Width(), C.Height(), R[0], R[1], R[2], R[3]), FMath::Abs(D[0]) <= 2 && FMath::Abs(D[1]) <= 2 && FMath::Abs(D[2]) <= 2 && FMath::Abs(D[3]) <= 2);
			const FString Row = Piece.Name.Left(Piece.Name.Find(TEXT(".")));
			if (Row.StartsWith(TEXT("check_")) || Row.StartsWith(TEXT("radio_")) || Row.StartsWith(TEXT("toggle_")))
			{
				// The label: right of the control and its gap.
				const int32 Control = PersonalUISizes::Px(Row.StartsWith(TEXT("toggle_")) ? ESize::ToggleWidth : ESize::CheckBox, Step) + PersonalUISizes::Px(ESize::Space3, Step);
				TextAreas.Add(Grow(FIntRect(C.Min.X + Control, C.Min.Y, C.Max.X, C.Max.Y), 2));
				TextAreas.Add(Grow(FIntRect(Ref.Min.X + Control, Ref.Min.Y, Ref.Max.X, Ref.Max.Y), 2));
			}
			else if (Row.StartsWith(TEXT("drop")))
			{
				// The text, between the frame and the arrow.
				for (const FIntRect& B : {C, Ref})
				{
					TextAreas.Add(FIntRect(B.Min.X + PersonalUISizes::CssPx(4.f, Step), B.Min.Y + PersonalUISizes::CssPx(3.f, Step), B.Max.X - PersonalUISizes::CssPx(28.f, Step), B.Max.Y - PersonalUISizes::CssPx(3.f, Step)));
				}
			}
			else if (Row == TEXT("tab"))
			{
				// The label inside the tab's band.
				const TSharedPtr<SPersonalUITabs> Tabs = StaticCastSharedPtr<SPersonalUITabs>(Piece.Widget);
				const FIntRect T = RectOf(Tabs->GetTabs()[0]);
				const int32 In = PersonalUISizes::CssPx(4.f, Step);
				TextAreas.Add(Grow(FIntRect(T.Min.X + In, T.Min.Y + In, T.Max.X - In, T.Max.Y - In), 2));
			}
			else if (Row == TEXT("row"))
			{
				TextAreas.Add(Grow(FIntRect(C.Min.X + PersonalUISizes::CssPx(6.f, Step), C.Min.Y + PersonalUISizes::CssPx(4.f, Step), C.Max.X - PersonalUISizes::CssPx(6.f, Step), C.Max.Y - PersonalUISizes::CssPx(5.f, Step)), 1));
			}
			else if (Row.StartsWith(TEXT("menu")))
			{
				// The row's text, left of the arrow's margin.
				TextAreas.Add(Grow(FIntRect(C.Min.X + PersonalUISizes::CssPx(8.f, Step), C.Min.Y + PersonalUISizes::CssPx(5.f, Step), C.Max.X - PersonalUISizes::CssPx(30.f, Step), C.Max.Y - PersonalUISizes::CssPx(5.f, Step)), 1));
			}
		}

		// Pixels outside the text, row by row over the rows built so far.
		double AllSum = 0;
		int64 AllCount = 0, AllOver = 0;
		TArray<FString> RowLines;
		const TConstArrayView<const TCHAR*> Rows = PersonalUIControlBoard::Rows();
		for (int32 Row = 0; Row < Rows.Num(); ++Row)
		{
			if (!PersonalUIControlBoard::IsBuilt(Rows[Row]))
			{
				continue;
			}
			const int32 Top = FMath::RoundToInt((48.f + 52.f * Row) * K), Bottom = FMath::RoundToInt((48.f + 52.f * (Row + 1)) * K);
			double Sum = 0;
			int64 Count = 0, Over = 0;
			for (int32 Y = Top; Y < FMath::Min3(Bottom, Client.H, Reference.H); ++Y)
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
			AllSum += Sum;
			AllCount += Count;
			AllOver += Over;
			RowLines.Add(FString::Printf(TEXT("  %s: %.2f, %.2f%%"), Rows[Row], Count ? Sum / Count : 0.0, Count ? 100.0 * Over / Count : 0.0));
		}
		Summary.Add(FString::Printf(TEXT("%d | %.1f (%s) | %.2f, %.2f%% | client %dx%d, reference %dx%d"), Step, Worst, *WorstPiece,
			AllCount ? AllSum / AllCount : 0.0, AllCount ? 100.0 * AllOver / AllCount : 0.0, Client.W, Client.H, Reference.W, Reference.H));
		AddInfo(Summary.Last());
		Summary.Append(RowLines);
	}

	// Every gem symbol centered on its gem body within 1 px: the drawn pixels of the gem with its symbol against the gem alone.
	Summary.Add(TEXT("Gem symbols: the symbol's drawn pixels against the gem body's middle (x, y), the largest of each set"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		for (const bool bSmall : {false, true})
		{
			const TArray<FString> Names = Style.SymbolNames(bSmall);
			TestTrue(FString::Printf(TEXT("%s gem symbols listed"), bSmall ? TEXT("Small") : TEXT("Regular")), Names.Num() > 0);
			const int32 Gem = PersonalUISizes::Px(bSmall ? ESize::GemSmall : ESize::Gem, Step);
			const int32 Cell = Gem + 2 * PersonalUISizes::CssPx(16.f, Step);
			for (const bool bOn : {false, true})
			{
				TArray<TSharedPtr<SWidget>> Gems;
				auto Strip = [&](bool bNoSymbol, TArray<TSharedPtr<SWidget>>* OutGems)
				{
					const TSharedRef<SPersonalUIPixelCanvas> Canvas = SNew(SPersonalUIPixelCanvas, FIntPoint(Cell * Names.Num(), Cell));
					for (int32 I = 0; I < Names.Num(); ++I)
					{
						const TSharedRef<SPersonalUIGem> G = SNew(SPersonalUIGem).Symbol(Names[I]).bSmall(bSmall).bToggle(true).bOn(bOn)
							.bNoSymbol(bNoSymbol).ForceLook(EPersonalUIPressLook::Ready);
						Canvas->Add(G, FVector2D(Cell * (I + 0.5), Cell / 2.0));
						if (OutGems)
						{
							OutGems->Add(G);
						}
					}
					return Canvas;
				};
				const FIntPoint StripSize(Cell * Names.Num(), Cell);
				const FPicture With = Render(OnGround(Strip(false, &Gems)), StripSize);
				const FPicture Without = Render(OnGround(Strip(true, nullptr)), StripSize);
				double WorstX = 0, WorstY = 0;
				FString WorstName;
				for (int32 I = 0; I < Names.Num(); ++I)
				{
					const FIntRect Box = RectOf(Gems[I]);
					const FInk Ink = InkBetween(With, Without, FIntRect(Box.Min - FIntPoint(Gem / 2, Gem / 2), Box.Max + FIntPoint(Gem / 2, Gem / 2)));
					const double Dx = Ink.CenterX() - (Box.Min.X + Box.Max.X) / 2.0, Dy = Ink.CenterY() - (Box.Min.Y + Box.Max.Y) / 2.0;
					const FString Where = FString::Printf(TEXT("%d %s %s gem, %s"), Step, *Names[I], bSmall ? TEXT("small") : TEXT("regular"), bOn ? TEXT("on") : TEXT("off"));
					TestTrue(Where + TEXT(": symbol drawn"), Ink.Count > 0);
					TestTrue(FString::Printf(TEXT("%s: symbol centered within 1 px (off x %+.1f, y %+.1f)"), *Where, Dx, Dy), Ink.Count > 0 && FMath::Abs(Dx) <= 1.0 && FMath::Abs(Dy) <= 1.0);
					if (FMath::Max(FMath::Abs(Dx), FMath::Abs(Dy)) >= FMath::Max(FMath::Abs(WorstX), FMath::Abs(WorstY)))
					{
						WorstX = Dx;
						WorstY = Dy;
						WorstName = Names[I];
					}
				}
				Summary.Add(FString::Printf(TEXT("%d %s gems, %s, %d symbols: largest off x %+.1f, y %+.1f (%s)"), Step, bSmall ? TEXT("small") : TEXT("regular"),
					bOn ? TEXT("on") : TEXT("off"), Names.Num(), WorstX, WorstY, *WorstName));
				AddInfo(Summary.Last());
			}
		}

		// The × of winbtn_close in its button, both ways: the baked image against the empty button of the same look (held: 2 css
		// px lower by design).
		const int32 Button = PersonalUISizes::Px(ESize::WindowButton, Step);
		const TCHAR* MarkPieces[3][2] = {{TEXT("winbtn_close"), TEXT("winbtn")}, {TEXT("winbtn_close_hover"), TEXT("winbtn_hover")}, {TEXT("winbtn_close_held"), TEXT("winbtn_held")}};
		const TCHAR* LookNames[] = {TEXT("ready"), TEXT("hover"), TEXT("held")};
		for (int32 I = 0; I < 3; ++I)
		{
			FPicture Mark, Empty;
			// Plan 48: the pictures as drawn at the step (resampled between the made steps).
			if (!TestTrue(FString::Printf(TEXT("%s at %d%% read"), MarkPieces[I][0], Step), LoadPng(PersonalUITestTextures::Png(MarkPieces[I][0], Step), Mark)
				&& LoadPng(PersonalUITestTextures::Png(MarkPieces[I][1], Step), Empty)))
			{
				continue;
			}
			const int32 Pad = Style.PadPx(MarkPieces[I][0]);
			const FInk Ink = InkBetween(Mark, Empty, FIntRect(Pad, Pad, Pad + Button, Pad + Button), true);
			const int32 Lower = I == 2 ? PersonalUISizes::CssPx(2.f, Step) : 0;
			const double Dx = Ink.CenterX() - Pad - Button / 2.0, Dy = Ink.CenterY() - Pad - Button / 2.0 - Lower;
			Summary.Add(FString::Printf(TEXT("%d close mark %s | x %d..%d, y %d..%d in a %d px button | off x %+.1f, y %+.1f%s"), Step, LookNames[I],
				Ink.MinX - Pad, Ink.MaxX - Pad, Ink.MinY - Pad, Ink.MaxY - Pad, Button, Dx, Dy, Lower ? *FString::Printf(TEXT(" (after %d px lower)"), Lower) : TEXT("")));
			AddInfo(Summary.Last());
			TestTrue(FString::Printf(TEXT("%d close mark %s: centered in its button within 1 px both ways (off x %+.1f, y %+.1f)"), Step, LookNames[I], Dx, Dy),
				Ink.Count > 0 && FMath::Abs(Dx) <= 1.0 && FMath::Abs(Dy) <= 1.0);
		}
	}

	// For review: both dropdowns open at 120%.
	{
		PersonalUIScale::SetTestStep(120);
		TSharedPtr<SPersonalUISelect> Stone, Green;
		const TSharedRef<SWidget> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(Stone, SPersonalUISelect).WidthCss(150).Options({TEXT("Sort by Type"), TEXT("Sort by Name"), TEXT("Sort by Burden")})]
			+ SHorizontalBox::Slot().AutoWidth().Padding(PersonalUIScale::Units(PersonalUISizes::CssPx(14.f, 120)), 0.f, 0.f, 0.f)
				[SAssignNew(Green, SPersonalUISelect).bGreen(true).WidthCss(150).Options({TEXT("Weenies"), TEXT("Landblocks"), TEXT("Quests")})];
		Stone->Open();
		Green->Open();
		const FIntPoint Canvas(PersonalUISizes::CssPx(400.f, 120), PersonalUISizes::CssPx(200.f, 120));
		const TSharedRef<SWidget> Framed = SNew(SBox).WidthOverride(PersonalUIScale::Units(Canvas.X)).HeightOverride(PersonalUIScale::Units(Canvas.Y))
			.HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(PersonalUIScale::Units(PersonalUISizes::CssPx(24.f, 120)))[Row];
		const FPicture Open = Render(OnGround(Framed), Canvas);
		TestTrue(TEXT("Open dropdowns saved"), SavePng(Out / TEXT("Dropdowns_open_120.png"), Open));
		Stone->Close();
		Green->Close();
	}

	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("B2_summary.txt")));
	AddInfo(FString::Printf(TEXT("Pictures in %s"), *Out));
	return true;
}

// Press and release over each control, moving off, disabled controls, the toggle gem's looks, the dropdown, the slider and a
// focused text input.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIControlsLogicTest, "ACE.Personal.UI.Controls.Logic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIControlsLogicTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIControlsTests;
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT
	{
		PersonalUIScale::SetTestStep(0);
	};
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();

	// One-action gem (small): acts once on a release over it; held is the green body with the on symbol 1 css px lower.
	{
		int32 Acts = 0;
		const TSharedRef<SPersonalUIGem> Gem = SNew(SPersonalUIGem).Symbol(TEXT("zoom_in")).bSmall(true).OnClicked(FSimpleDelegate::CreateLambda([&Acts] { ++Acts; }));
		FMouse Mouse(Gem, FVector2f(28.f, 28.f));
		TestEqual(TEXT("Gem: ready body"), Gem->GetBodyName(), FName(TEXT("gem_sm_off")));
		TestEqual(TEXT("Gem: ready symbol"), Gem->GetSymbolName(), FName(TEXT("sym_zoom_in_sm_off")));
		Mouse.MoveOn();
		TestEqual(TEXT("Gem: hover body"), Gem->GetBodyName(), FName(TEXT("gem_sm_off_hover")));
		TestEqual(TEXT("Gem: hover keeps the symbol"), Gem->GetSymbolName(), FName(TEXT("sym_zoom_in_sm_off")));
		Mouse.Down();
		TestEqual(TEXT("Gem: held body"), Gem->GetBodyName(), FName(TEXT("gem_sm_held")));
		TestEqual(TEXT("Gem: held symbol is the on one"), Gem->GetSymbolName(), FName(TEXT("sym_zoom_in_sm_on")));
		TestTrue(TEXT("Gem: held symbol lower"), Gem->IsSymbolLowered());
		Mouse.Up();
		TestEqual(TEXT("Gem: press and release over it acts once"), Acts, 1);
		TestFalse(TEXT("Gem: a one-action gem does not stay on"), Gem->IsOn());
		Mouse.PressMoveOffRelease();
		TestEqual(TEXT("Gem: press, move off, release does nothing"), Acts, 1);
		Gem->SetEnabled(false);
		Mouse.MoveOn();
		TestTrue(TEXT("Gem disabled: no hover"), Gem->GetLook() == ELook::Ready);
		TestEqual(TEXT("Gem disabled: its body"), Gem->GetBodyName(), FName(TEXT("gem_sm_disabled")));
		Mouse.Down();
		Mouse.Up();
		Gem->Click();
		TestEqual(TEXT("Gem disabled: never acts"), Acts, 1);
		for (const int32 Step : PersonalUITestSteps::Steps())
		{
			PersonalUIScale::SetTestStep(Step);
			for (const TCHAR* Name : {TEXT("gem_sm_off"), TEXT("gem_sm_off_hover"), TEXT("gem_sm_held"), TEXT("gem_sm_disabled"), TEXT("sym_zoom_in_sm_off"), TEXT("sym_zoom_in_sm_on")})
			{
				TestFalse(FString::Printf(TEXT("%s at %d%% is read"), Name, Step), Style.IsFallback(Name));
			}
		}
		PersonalUIScale::SetTestStep(100);
	}

	// Toggle gem: off, held, on; on, held (on_held, symbol at 78%), off.
	{
		TArray<bool> Toggles;
		const TSharedRef<SPersonalUIGem> Gem = SNew(SPersonalUIGem).Symbol(TEXT("sort_by_item_type")).bToggle(true)
			.OnToggled(FOnPersonalUIBool::CreateLambda([&Toggles](bool bOn) { Toggles.Add(bOn); }));
		FMouse Mouse(Gem, FVector2f(38.f, 38.f));
		TestEqual(TEXT("Toggle gem off: body"), Gem->GetBodyName(), FName(TEXT("gem_off")));
		Mouse.MoveOn();
		TestEqual(TEXT("Toggle gem off: hover"), Gem->GetBodyName(), FName(TEXT("gem_off_hover")));
		Mouse.Down();
		TestEqual(TEXT("Toggle gem off: held"), Gem->GetBodyName(), FName(TEXT("gem_held")));
		TestEqual(TEXT("Toggle gem off: held symbol on"), Gem->GetSymbolName(), FName(TEXT("sym_sort_by_item_type_on")));
		Mouse.Up();
		TestTrue(TEXT("Toggle gem: on after the release"), Gem->IsOn());
		TestEqual(TEXT("Toggle gem on: hover"), Gem->GetBodyName(), FName(TEXT("gem_on_hover")));
		Mouse.MoveOff();
		TestEqual(TEXT("Toggle gem on: ready"), Gem->GetBodyName(), FName(TEXT("gem_on")));
		TestEqual(TEXT("Toggle gem on: symbol on"), Gem->GetSymbolName(), FName(TEXT("sym_sort_by_item_type_on")));
		TestEqual(TEXT("Toggle gem on: full color"), Gem->GetSymbolShade(), 1.f);
		Mouse.MoveOn();
		Mouse.Down();
		TestEqual(TEXT("Toggle gem on: held"), Gem->GetBodyName(), FName(TEXT("gem_on_held")));
		TestEqual(TEXT("Toggle gem on: held symbol at 78%"), Gem->GetSymbolShade(), 0.78f);
		TestTrue(TEXT("Toggle gem on: held symbol lower"), Gem->IsSymbolLowered());
		Mouse.MoveOff();
		TestEqual(TEXT("Toggle gem on: moved off while held shows on"), Gem->GetBodyName(), FName(TEXT("gem_on")));
		Mouse.Up();
		TestTrue(TEXT("Toggle gem on: released off it stays on"), Gem->IsOn());
		Mouse.Click();
		TestFalse(TEXT("Toggle gem: off again"), Gem->IsOn());
		TestEqual(TEXT("Toggle gem off: hover"), Gem->GetBodyName(), FName(TEXT("gem_off_hover")));
		TestEqual(TEXT("Toggle gem: two changes, on then off"), Toggles.Num() == 2 && Toggles[0] && !Toggles[1], true);
	}

	// Check box, radio, toggle: the whole row is the click area; the value changes on release over it.
	{
		struct FCase { EPersonalUICheckKind Kind; const TCHAR* Name; const TCHAR* Prefix; };
		for (const FCase& Case : {FCase{EPersonalUICheckKind::Checkbox, TEXT("Check box"), TEXT("check")}, FCase{EPersonalUICheckKind::Radio, TEXT("Radio"), TEXT("radio")},
			FCase{EPersonalUICheckKind::Toggle, TEXT("Toggle"), TEXT("toggle")}})
		{
			TArray<bool> Changes;
			const TSharedRef<SPersonalUICheck> Check = SNew(SPersonalUICheck).Kind(Case.Kind).Text(FText::FromString(TEXT("Far Terrain")))
				.OnChanged(FOnPersonalUIBool::CreateLambda([&Changes](bool bOn) { Changes.Add(bOn); }));
			FMouse Mouse(Check, FVector2f(120.f, 20.f));
			const FString P = Case.Prefix;
			TestEqual(FString::Printf(TEXT("%s: ready"), Case.Name), Check->GetPieceName(), FName(P + TEXT("_off")));
			Mouse.MoveOn();
			TestEqual(FString::Printf(TEXT("%s: hover"), Case.Name), Check->GetPieceName(), FName(P + TEXT("_off_hover")));
			Mouse.Down();
			TestEqual(FString::Printf(TEXT("%s: held"), Case.Name), Check->GetPieceName(), FName(P + TEXT("_off_held")));
			TestFalse(FString::Printf(TEXT("%s: no change while held"), Case.Name), Check->IsChecked());
			Mouse.Up();
			TestTrue(FString::Printf(TEXT("%s: on after the release"), Case.Name), Check->IsChecked());
			TestEqual(FString::Printf(TEXT("%s: on, hover"), Case.Name), Check->GetPieceName(), FName(P + TEXT("_on_hover")));
			Mouse.PressMoveOffRelease();
			TestTrue(FString::Printf(TEXT("%s: press, move off, release changes nothing"), Case.Name), Check->IsChecked());
			Mouse.Click();
			if (Case.Kind == EPersonalUICheckKind::Radio)
			{
				TestTrue(TEXT("Radio: a click on a radio that is on keeps it on"), Check->IsChecked());
				TestEqual(TEXT("Radio: one change"), Changes.Num(), 1);
			}
			else
			{
				TestFalse(FString::Printf(TEXT("%s: off after a second click"), Case.Name), Check->IsChecked());
				TestEqual(FString::Printf(TEXT("%s: two changes"), Case.Name), Changes.Num(), 2);
			}
			const bool bBefore = Check->IsChecked();
			Check->SetEnabled(false);
			Mouse.MoveOn();
			TestTrue(FString::Printf(TEXT("%s disabled: no hover"), Case.Name), Check->GetLook() == ELook::Ready);
			TestEqual(FString::Printf(TEXT("%s disabled: its piece"), Case.Name), Check->GetPieceName(), FName(P + (bBefore ? TEXT("_disabled_on") : TEXT("_disabled_off"))));
			Mouse.Down();
			Mouse.Up();
			Check->Click();
			TestEqual(FString::Printf(TEXT("%s disabled: never changes"), Case.Name), Check->IsChecked(), bBefore);
			for (const TCHAR* Suffix : {TEXT("_off"), TEXT("_off_hover"), TEXT("_off_held"), TEXT("_on"), TEXT("_on_hover"), TEXT("_on_held"), TEXT("_disabled_off"), TEXT("_disabled_on")})
			{
				TestFalse(FString::Printf(TEXT("%s%s is read"), *P, Suffix), Style.IsFallback(FName(P + Suffix)));
			}
		}
	}

	// Dropdown: opens on release, picks on release, Escape and a press outside close it without a change.
	{
		TArray<int32> Changes;
		const TSharedRef<SPersonalUISelect> Select = SNew(SPersonalUISelect).WidthCss(190).Options({TEXT("Sort by Type"), TEXT("Sort by Name"), TEXT("Sort by Burden")})
			.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([&Changes](int32 I) { Changes.Add(I); }));
		FMouse Face(Select->GetFace().ToSharedRef(), FVector2f(190.f, 32.f));
		Face.MoveOn();
		TestEqual(TEXT("Dropdown: hover face"), Select->GetFace()->GetPieceName(), FName(TEXT("drop_hover")));
		Face.Down();
		TestEqual(TEXT("Dropdown: held face"), Select->GetFace()->GetPieceName(), FName(TEXT("drop_held")));
		TestFalse(TEXT("Dropdown: not open while held"), Select->IsOpen());
		Face.Up();
		TestTrue(TEXT("Dropdown: opens on release"), Select->IsOpen());
		TestEqual(TEXT("Dropdown: open face"), Select->GetFace()->GetPieceName(), FName(TEXT("drop_open")));
		if (TestTrue(TEXT("Dropdown: three rows"), Select->GetList() && Select->GetList()->GetRows().Num() == 3))
		{
			const TSharedRef<SPersonalUISelectRow> Row0 = Select->GetList()->GetRows()[0].ToSharedRef();
			TestEqual(TEXT("Dropdown: the chosen row is selected"), Row0->GetPieceName(), FName(TEXT("drop_row_selected")));
			FMouse Row(Select->GetList()->GetRows()[2].ToSharedRef(), FVector2f(186.f, 28.f));
			Row.MoveOn();
			TestEqual(TEXT("Dropdown row: hover"), StaticCastSharedRef<SPersonalUISelectRow>(Row.Piece)->GetPieceName(), FName(TEXT("drop_row_hover")));
			Row.Down();
			TestEqual(TEXT("Dropdown row: held"), StaticCastSharedRef<SPersonalUISelectRow>(Row.Piece)->GetPieceName(), FName(TEXT("drop_row_held")));
			Row.MoveOff();
			Row.Up();
			TestTrue(TEXT("Dropdown row: press, move off, release keeps it open"), Select->IsOpen());
			TestEqual(TEXT("Dropdown row: and picks nothing"), Select->GetSelected(), 0);
			Row.Click();
			TestFalse(TEXT("Dropdown: a release on a row closes it"), Select->IsOpen());
			TestEqual(TEXT("Dropdown: and picks it"), Select->GetSelected(), 2);
			TestEqual(TEXT("Dropdown: one change, to 2"), Changes.Num() == 1 && Changes[0] == 2, true);
		}
		Face.Click();
		TestTrue(TEXT("Dropdown: open again"), Select->IsOpen());
		Select->OnKeyDown(FGeometry(), FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0));
		TestFalse(TEXT("Dropdown: Escape closes it"), Select->IsOpen());
		TestEqual(TEXT("Dropdown: Escape changes nothing"), Select->GetSelected(), 2);
		{
			const bool bWasActive = FPersonalNewInterface::IsActive();
			FPersonalNewInterface::SetActive(true);
			ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
			Face.Click();
			TestTrue(TEXT("Dropdown: Escape in the game closes the list first"), FPersonalNewInterface::HandleEscape(false));
			TestFalse(TEXT("Dropdown: closed by the game's Escape"), Select->IsOpen());
			TestFalse(TEXT("Dropdown: nothing left for Escape"), FPersonalNewInterface::HandleEscape(false));
		}
		Face.Click();
		PersonalUIControls::HandlePressAt(FVector2D(5000.0, 5000.0));
		TestFalse(TEXT("Dropdown: a press outside closes it"), Select->IsOpen());
		TestEqual(TEXT("Dropdown: still one change"), Changes.Num(), 1);
		Select->SetEnabled(false);
		Face.Click();
		TestFalse(TEXT("Dropdown disabled: does not open"), Select->IsOpen());
		TestTrue(TEXT("Dropdown disabled: no hover"), Select->GetFace()->GetLook() == ELook::Ready);

		// Placement: below the face; above it when there is no room below; inside the screen.
		const FSlateRect Screen(0.f, 0.f, 1000.f, 800.f);
		TestTrue(TEXT("List below the face"), SPersonalUISelect::PlaceList(FSlateRect(100.f, 100.f, 290.f, 132.f), FVector2D(190.0, 88.0), 3.f, Screen) == FVector2D(100.0, 135.0));
		TestTrue(TEXT("List above the face near the bottom"), SPersonalUISelect::PlaceList(FSlateRect(100.f, 750.f, 290.f, 782.f), FVector2D(190.0, 88.0), 3.f, Screen) == FVector2D(100.0, 659.0));
		TestTrue(TEXT("List moved left at the right edge"), SPersonalUISelect::PlaceList(FSlateRect(900.f, 100.f, 1090.f, 132.f), FVector2D(190.0, 88.0), 3.f, Screen) == FVector2D(810.0, 135.0));
		TestTrue(TEXT("A list taller than the room stays inside from the top"), FMath::IsNearlyZero(SPersonalUISelect::PlaceList(FSlateRect(100.f, 40.f, 290.f, 72.f), FVector2D(190.0, 900.0), 3.f, Screen).Y));

		// More options than rows: the list scrolls with the wheel and marks itself so the camera does not zoom over it.
		TArray<FString> Many;
		for (int32 I = 0; I < 12; ++I)
		{
			Many.Add(FString::Printf(TEXT("Option %d"), I + 1));
		}
		const TSharedRef<SPersonalUISelect> Long = SNew(SPersonalUISelect).Options(Many).MaxRows(8);
		Long->Open();
		if (TestTrue(TEXT("Long dropdown open"), Long->GetList().IsValid()))
		{
			TestEqual(TEXT("Long dropdown: 8 rows shown"), Long->GetList()->GetRows().Num(), 8);
			TestTrue(TEXT("Long dropdown: uses the wheel"), PersonalUIWheel::UsesWheel(*Long->GetList()));
			Long->GetList()->ScrollRows(10);
			TestEqual(TEXT("Long dropdown: scrolls to the last rows and stops"), Long->GetList()->GetFirstRow(), 4);
			Long->GetList()->ScrollRows(-10);
			TestEqual(TEXT("Long dropdown: back to the top and stops"), Long->GetList()->GetFirstRow(), 0);
		}
		Long->Close();
		Select->SetEnabled(true);
		Face.Click();
		TestFalse(TEXT("Short dropdown: does not use the wheel"), Select->GetList() && PersonalUIWheel::UsesWheel(*Select->GetList()));
		Select->Close();
		for (const TCHAR* Name : {TEXT("drop_ready"), TEXT("drop_hover"), TEXT("drop_held"), TEXT("drop_open"), TEXT("drop_list"), TEXT("drop_row_ready"), TEXT("drop_row_hover"),
			TEXT("drop_row_held"), TEXT("drop_row_selected"), TEXT("drop_green_ready"), TEXT("drop_green_hover"), TEXT("drop_green_held"), TEXT("drop_green_open"),
			TEXT("drop_green_list"), TEXT("drop_green_row_ready"), TEXT("drop_green_row_hover"), TEXT("drop_green_row_held"), TEXT("drop_green_row_selected")})
		{
			TestFalse(FString::Printf(TEXT("%s is read"), Name), Style.IsFallback(Name));
		}
	}

	// Slider: a press on the track moves the handle there; a press on the handle keeps it; held while dragging, also off it.
	{
		TArray<float> Values;
		const TSharedRef<SPersonalUISlider> Slider = SNew(SPersonalUISlider).WidthCss(170).MinValue(0.f).MaxValue(100.f).Value(40.f)
			.OnValueChanged(FOnPersonalUIValue::CreateLambda([&Values](float V) { Values.Add(V); }));
		FMouse Mouse(Slider, FVector2f(170.f, 22.f));
		TestEqual(TEXT("Slider: handle at 40% of the travel"), Slider->HandleLeftPx(40.f), FMath::RoundToInt(0.4f * (170 - 16)));
		auto At = [&Mouse](float X) { return Mouse.Event(EKeys::LeftMouseButton, FVector2D(10.0 + X, 21.0)); };
		Mouse.MoveOn();
		TestTrue(TEXT("Slider: hover"), Slider->GetSliderLook() == ELook::Hover);
		Slider->OnMouseButtonDown(Mouse.Geometry, At(85.f));
		TestTrue(TEXT("Slider: a press on the track moves the handle's middle there"), FMath::IsNearlyEqual(Slider->GetValue(), 50.f, 0.01f));
		TestTrue(TEXT("Slider: held while dragging"), Slider->GetSliderLook() == ELook::Held);
		Slider->OnMouseMove(Mouse.Geometry, At(500.f));
		Slider->OnMouseLeave(At(500.f));
		TestTrue(TEXT("Slider: dragging past the end gives the maximum"), FMath::IsNearlyEqual(Slider->GetValue(), 100.f, 0.01f));
		TestTrue(TEXT("Slider: still held off the slider"), Slider->GetSliderLook() == ELook::Held);
		Slider->OnMouseButtonUp(Mouse.Geometry, At(500.f));
		TestTrue(TEXT("Slider: ready after the release off it"), Slider->GetSliderLook() == ELook::Ready);
		TestTrue(TEXT("Slider: the value stays"), FMath::IsNearlyEqual(Slider->GetValue(), 100.f, 0.01f));
		Slider->SetValue(50.f);
		Slider->OnMouseEnter(Mouse.Geometry, At(80.f));
		Slider->OnMouseButtonDown(Mouse.Geometry, At(80.f));
		TestTrue(TEXT("Slider: a press on the handle does not move it"), FMath::IsNearlyEqual(Slider->GetValue(), 50.f, 0.01f));
		Slider->OnMouseMove(Mouse.Geometry, At(80.f + 15.4f));
		TestTrue(TEXT("Slider: dragging the handle moves it with the cursor"), FMath::IsNearlyEqual(Slider->GetValue(), 60.f, 0.1f));
		Slider->OnMouseButtonUp(Mouse.Geometry, At(80.f + 15.4f));
		const int32 Before = Values.Num();
		const float Value = Slider->GetValue();
		Slider->SetEnabled(false);
		Slider->OnMouseButtonDown(Mouse.Geometry, At(10.f));
		Slider->OnMouseButtonUp(Mouse.Geometry, At(10.f));
		TestTrue(TEXT("Slider disabled: no hover"), Slider->GetSliderLook() == ELook::Ready);
		TestEqual(TEXT("Slider disabled: the value stays"), Slider->GetValue(), Value);
		TestEqual(TEXT("Slider disabled: no change reported"), Values.Num(), Before);
		for (const TCHAR* Name : {TEXT("slider_track"), TEXT("slider_handle_ready"), TEXT("slider_handle_hover"), TEXT("slider_handle_held"), TEXT("input"), TEXT("input_low")})
		{
			TestFalse(FString::Printf(TEXT("%s is read"), Name), Style.IsFallback(Name));
		}
	}

	// A focused text input takes the keys; the game (a registered game viewport) gets none of them until editing ends.
	if (FSlateApplication::IsInitialized())
	{
		class FGameViewport : public ISlateViewport
		{
		public:
			int32 Keys = 0;
			virtual FIntPoint GetSize() const override { return FIntPoint(320, 100); }
			virtual FSlateShaderResource* GetViewportRenderTargetTexture() const override { return nullptr; }
			virtual bool RequiresVsync() const override { return false; }
			virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& Event) override { ++Keys; return FReply::Handled(); }
		};
		FSlateApplication& Slate = FSlateApplication::Get();
		const TSharedRef<FGameViewport> Game = MakeShared<FGameViewport>();
		const TSharedRef<SViewport> Viewport = SNew(SViewport).ViewportInterface(Game);
		TArray<ETextCommit::Type> Commits;
		const TSharedRef<SPersonalUITextInput> Input = SNew(SPersonalUITextInput).Kind(EPersonalUIInputKind::Single).WidthCss(220)
			.OnTextCommitted(FOnTextCommitted::CreateLambda([&Commits](const FText&, ETextCommit::Type Type) { Commits.Add(Type); }));
		const TSharedRef<SPersonalUITextInput> Area = SNew(SPersonalUITextInput).Kind(EPersonalUIInputKind::Area).WidthCss(300).HeightCss(64);
		const TSharedRef<SWindow> Window = SNew(SWindow).ClientSize(FVector2D(400.0, 300.0))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()[Viewport]
				+ SVerticalBox::Slot().AutoHeight()[Input]
				+ SVerticalBox::Slot().AutoHeight()[Area]
			];
		const TSharedPtr<SViewport> PreviousViewport = Slate.GetGameViewport();
		const TSharedPtr<SWidget> PreviousFocus = Slate.GetUserFocusedWidget(0);
		Slate.AddWindow(Window, false);
		Slate.RegisterGameViewport(Viewport);
		ON_SCOPE_EXIT
		{
			Slate.UnregisterGameViewport();
			if (PreviousViewport)
			{
				Slate.RegisterGameViewport(PreviousViewport.ToSharedRef());
			}
			Slate.RequestDestroyWindow(Window);
			if (PreviousFocus)
			{
				Slate.SetUserFocus(0, PreviousFocus);
			}
		};
		auto Key = [&Slate](FKey K)
		{
			Slate.ProcessKeyDownEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0));
			Slate.ProcessKeyUpEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0));
		};
		auto Type = [&Slate, &Key](const FString& Text)
		{
			for (const TCHAR C : Text)
			{
				Key(FKey(*FString::Printf(TEXT("%c"), FChar::ToUpper(C))));
				Slate.ProcessKeyCharEvent(FCharacterEvent(C, FModifierKeysState(), 0, false));
			}
		};
		Slate.SetAllUserFocusToGameViewport();
		Key(EKeys::W);
		TestEqual(TEXT("Text input: the game gets keys before editing"), Game->Keys, 1);
		Input->BeginEditing();
		TestTrue(TEXT("Text input: editing"), Input->IsEditing());
		TestTrue(TEXT("Text input: the game's text check sees it (no game keys)"), ACEInputBindings::IsTextEntryFocused());
		Type(TEXT("wasd"));
		TestEqual(TEXT("Text input: the typed keys go to it"), Input->GetText().ToString(), FString(TEXT("wasd")));
		TestEqual(TEXT("Text input: the game gets none of them"), Game->Keys, 1);
		Key(EKeys::Escape);
		TestFalse(TEXT("Text input: Escape ends editing"), Input->IsEditing());
		TestFalse(TEXT("Text input: the game's text check is clear"), ACEInputBindings::IsTextEntryFocused());
		TestTrue(TEXT("Text input: the keyboard is back in the game"), Viewport->HasKeyboardFocus());
		TestEqual(TEXT("Text input: Escape keeps the text"), Input->GetText().ToString(), FString(TEXT("wasd")));
		Key(EKeys::W);
		TestEqual(TEXT("Text input: the game gets keys again"), Game->Keys, 2);
		Input->BeginEditing();
		Key(EKeys::Enter);
		TestFalse(TEXT("Text input: Enter ends editing"), Input->IsEditing());
		TestEqual(TEXT("Text input: Enter commits once"), Commits.FilterByPredicate([](ETextCommit::Type T) { return T == ETextCommit::OnEnter; }).Num(), 1);
		TestTrue(TEXT("Text input: the keyboard is back in the game after Enter"), Viewport->HasKeyboardFocus());
		Input->BeginEditing();
		PersonalUIControls::HandlePressAt(FVector2D(5000.0, 5000.0));
		TestFalse(TEXT("Text input: a press outside ends editing"), Input->IsEditing());
		Area->BeginEditing();
		TestTrue(TEXT("Text area: editing"), Area->IsEditing());
		TestTrue(TEXT("Text area: the game's text check sees it"), ACEInputBindings::IsTextEntryFocused());
		Type(TEXT("notes"));
		Key(EKeys::Enter);
		TestTrue(TEXT("Text area: Enter does not end editing"), Area->IsEditing());
		Key(EKeys::Escape);
		TestFalse(TEXT("Text area: Escape ends editing"), Area->IsEditing());
		TestTrue(TEXT("Text area: the typed text is kept"), Area->GetText().ToString().StartsWith(TEXT("notes")));
		TestEqual(TEXT("Text area: the game got none of its keys"), Game->Keys, 2);
	}
	else
	{
		AddInfo(TEXT("No Slate application: the text input's keyboard checks were skipped."));
	}
	return true;
}

namespace PersonalUIControlsTests
{
	FPointerEvent Wheel(float Delta, FVector2D At = FVector2D(20.0, 20.0))
	{
		return FPointerEvent(0, At, At, TSet<FKey>(), EKeys::MouseWheelAxis, Delta, FModifierKeysState());
	}

	void PaintVirtual(const TSharedRef<SVirtualWindow>& Window)
	{
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			Window->SlatePrepass(1.f);
			FSlateWindowElementList Elements(Window);
			Window->PaintWindow(FSlateApplication::Get().GetCurrentTime(), 0.f, Elements, FWidgetStyle(), true);
		}
	}

	/** Mean difference and share over 24 of the pixels in an area, outside the text areas. */
	struct FPixelStats
	{
		double Sum = 0;
		int64 Count = 0;
		int64 Over = 0;
		void Add(const FPicture& A, const FPicture& B, const FIntRect& Area, const TArray<FIntRect>& Skip)
		{
			for (int32 Y = FMath::Max(0, Area.Min.Y); Y < FMath::Min3(Area.Max.Y, A.H, B.H); ++Y)
			{
				for (int32 X = FMath::Max(0, Area.Min.X); X < FMath::Min3(Area.Max.X, A.W, B.W); ++X)
				{
					const FIntPoint P(X, Y);
					if (Skip.ContainsByPredicate([&P](const FIntRect& R) { return R.Contains(P); }))
					{
						continue;
					}
					const FColor C = A.At(X, Y), D = B.At(X, Y);
					const int32 DR = FMath::Abs(C.R - D.R), DG = FMath::Abs(C.G - D.G), DB = FMath::Abs(C.B - D.B);
					Sum += (DR + DG + DB) / 3.0;
					++Count;
					Over += FMath::Max3(DR, DG, DB) > 24 ? 1 : 0;
				}
			}
		}
		double Mean() const { return Count ? Sum / Count : 0.0; }
		double Share() const { return Count ? 100.0 * Over / Count : 0.0; }
	};
}

// The B2_Window board at every step against the palette's pictures: each piece's place against rects.json within 2 px, and the
// pixels outside text, piece by piece.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIControlsWindowPicturesTest, "ACE.Personal.UI.Controls.WindowPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIControlsWindowPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIControlsTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIControls::SetListInPlaceForTests(true);
	ON_SCOPE_EXIT
	{
		PersonalUIControls::SetListInPlaceForTests(false);
		PersonalUIScale::SetTestStep(0);
	};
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
	Summary.Add(TEXT("B2_Window | layout: largest difference (px) and the piece | pixels outside text: mean difference, share > 24"));
	TArray<FString> ThinLines;
	ThinLines.Add(TEXT("Thin lines (thin-line 144,120,84) | step | where | client | reference"));

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		auto Css = [Step](float V) { return PersonalUISizes::CssPx(V, Step); };
		TArray<PersonalUIControlBoard::FPiece> Pieces;
		const TSharedRef<SWidget> Board = PersonalUIWindowBoard::Make(48.f, true, &Pieces);
		const FIntPoint Size = PersonalUIWindowBoard::SizePx(48.f);
		const FPicture Client = Render(OnGround(Board), Size);
		TestTrue(FString::Printf(TEXT("B2_Window at %d%% saved"), Step), SavePng(Out / FString::Printf(TEXT("%d/B2_Window.png"), Step), Client));
		TestEqual(FString::Printf(TEXT("B2_Window at %d%%: every piece placed"), Step), Pieces.Num(), PersonalUIWindowBoard::Names().Num());

		PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, TEXT("B2_Window"), Client, Out / FString::Printf(TEXT("%d/B2_Window"), Step));
		if (PersonalUIWholePicture::At(Step))
		{
			// Plan 48 fixes: no palette rectangles at this step.
			continue;
		}
		FPicture Reference;
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		const TSharedPtr<FJsonObject>* BoardObject = nullptr;
		if (!bReferences || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/B2_Window.png"), Step), Reference)
			|| !Rects->TryGetObjectField(FString::FromInt(Step), StepObject) || !(*StepObject)->TryGetObjectField(TEXT("B2_Window"), BoardObject))
		{
			continue;
		}
		{
			FPicture Pair;
			const int32 Gap = 16;
			Pair.W = Reference.W + Gap + Client.W;
			Pair.H = FMath::Max(Reference.H, Client.H);
			Pair.Pixels.Init(FColor(16, 16, 18, 255), Pair.W * Pair.H);
			for (int32 Y = 0; Y < Reference.H; ++Y) for (int32 X = 0; X < Reference.W; ++X) Pair.Pixels[Y * Pair.W + X] = Reference.At(X, Y);
			for (int32 Y = 0; Y < Client.H; ++Y) for (int32 X = 0; X < Client.W; ++X) Pair.Pixels[Y * Pair.W + Reference.W + Gap + X] = Client.At(X, Y);
			SavePng(Out / FString::Printf(TEXT("%d/B2_Window_pair.png"), Step), Pair);
		}
		TestTrue(FString::Printf(TEXT("B2_Window at %d%%: canvas %dx%d against the reference's %dx%d within 1 px"), Step, Client.W, Client.H, Reference.W, Reference.H),
			FMath::Abs(Client.W - Reference.W) <= 1 && FMath::Abs(Client.H - Reference.H) <= 1);

		// Layout, and the text areas (from the client's pieces, which sit within 2 px of the reference's), left out of the pixels.
		double Worst = 0;
		FString WorstPiece;
		TArray<FIntRect> TextAreas;
		TArray<TPair<FString, FIntRect>> Areas;
		auto Inset = [&](const FIntRect& R, float L, float T, float Rt, float B)
		{
			TextAreas.Add(FIntRect(R.Min.X + Css(L) - 2, R.Min.Y + Css(T) - 2, R.Max.X - Css(Rt) + 2, R.Max.Y - Css(B) + 2));
		};
		for (const PersonalUIControlBoard::FPiece& Piece : Pieces)
		{
			FIntRect Ref;
			double R[4];
			if (!TestTrue(FString::Printf(TEXT("rects.json has %s at %d%%"), *Piece.Name, Step), RefRect(*BoardObject, Piece.Name, Ref, R)))
			{
				continue;
			}
			const FIntRect C = RectOf(Piece.Widget);
			const double D[] = {C.Min.X - R[0], C.Min.Y - R[1], C.Width() - R[2], C.Height() - R[3]};
			for (const double V : D)
			{
				if (FMath::Abs(V) > Worst)
				{
					Worst = FMath::Abs(V);
					WorstPiece = Piece.Name;
				}
			}
			TestTrue(FString::Printf(TEXT("B2_Window at %d%%: %s within 2 px (client %d,%d %dx%d, reference %.1f,%.1f %.1fx%.1f)"), Step, *Piece.Name,
				C.Min.X, C.Min.Y, C.Width(), C.Height(), R[0], R[1], R[2], R[3]), FMath::Abs(D[0]) <= 2 && FMath::Abs(D[1]) <= 2 && FMath::Abs(D[2]) <= 2 && FMath::Abs(D[3]) <= 2);
			Areas.Add({Piece.Name, FIntRect(C.Min - FIntPoint(Css(4.f), Css(4.f)), C.Max + FIntPoint(Css(4.f), Css(4.f)))});

			const FString& N = Piece.Name;
			if (N.StartsWith(TEXT("input")) || N == TEXT("textarea"))
			{
				Inset(C, 4, 4, 4, 4);
			}
			else if (N.StartsWith(TEXT("drop")))
			{
				Inset(C, 4, 3, 28, 3);
				const TSharedPtr<SPersonalUISelect> Select = StaticCastSharedPtr<SPersonalUISelect>(Piece.Widget);
				if (Select->GetList())
				{
					for (const TSharedPtr<SPersonalUISelectRow>& Row : Select->GetList()->GetRows())
					{
						Inset(RectOf(Row), 6, 4, 6, 4);
					}
				}
			}
			else if (N == TEXT("sections") || N == TEXT("tabs"))
			{
				for (const TSharedPtr<SPersonalUITab>& Tab : StaticCastSharedPtr<SPersonalUITabs>(Piece.Widget)->GetTabs())
				{
					Inset(RectOf(Tab), 6, 6, 6, 6);
				}
			}
			else if (N == TEXT("scrollbox"))
			{
				for (int32 Row = 0; Row < 5; ++Row)
				{
					const FIntRect Band(C.Min.X, C.Min.Y + Css(32.f * Row), C.Max.X - Css(14.f), FMath::Min(C.Max.Y, C.Min.Y + Css(32.f * (Row + 1))));
					Inset(Band, 6, 4, 6, 6);
				}
				// The thin lines (stage D1, prompt 1c: every thin 1 css px line is thin-line, #907854): the box's line (the list_box
				// bake), the line between the list and the scrollbar and the lines at the scrollbar's two caps (drawn in code), in the
				// client's picture and at the same place of the reference. At 80 the art's own line (the box's) is mixed with its edge
				// (0.8 px): there it only has to be the reference's color.
				const int32 One = Css(1.f), Bar = Css(14.f);
				struct FProbe
				{
					const TCHAR* Name;
					/** From the box's top left. */
					FIntPoint At;
					/** A line of the box's art, not drawn in code. */
					bool bArt = false;
				};
				const FProbe Probes[] = {
					{TEXT("the box's left line"), FIntPoint(-One, C.Height() / 2), true},
					{TEXT("the box's top line"), FIntPoint(C.Width() / 3, -One), true},
					{TEXT("the line between the list and the scrollbar"), FIntPoint(C.Width() - Bar - One, C.Height() / 2)},
					{TEXT("the line under the scrollbar's top cap"), FIntPoint(C.Width() - Bar / 2, Bar)},
					{TEXT("the line over the scrollbar's bottom cap"), FIntPoint(C.Width() - Bar / 2, C.Height() - Bar - One)},
				};
				auto IsThinLine = [](const FColor& Color) { return FMath::Abs(Color.R - 0x90) <= 2 && FMath::Abs(Color.G - 0x78) <= 2 && FMath::Abs(Color.B - 0x54) <= 2; };
				for (const FProbe& Probe : Probes)
				{
					// At 80 and 120 the reference is the client's own picture: the same place (the rectangles there are up to 2 px off).
					const FIntPoint Ours = C.Min + Probe.At, Theirs = (PersonalUIWholePicture::Compared(Step) ? C.Min : Ref.Min) + Probe.At;
					if (Ours.X < 0 || Ours.Y < 0 || Ours.X >= Client.W || Ours.Y >= Client.H || Theirs.X < 0 || Theirs.Y < 0 || Theirs.X >= Reference.W || Theirs.Y >= Reference.H)
					{
						continue;
					}
					const FColor A = Client.At(Ours.X, Ours.Y), B = Reference.At(Theirs.X, Theirs.Y);
					ThinLines.Add(FString::Printf(TEXT("%d | scroll box, %s | client %d,%d,%d | reference %d,%d,%d"), Step, Probe.Name, A.R, A.G, A.B, B.R, B.G, B.B));
					AddInfo(ThinLines.Last());
					TestTrue(FString::Printf(TEXT("B2_Window at %d%%: %s has the reference's color (%d,%d,%d, reference %d,%d,%d)"), Step, Probe.Name, A.R, A.G, A.B, B.R, B.G, B.B),
						FMath::Abs(A.R - B.R) <= 2 && FMath::Abs(A.G - B.G) <= 2 && FMath::Abs(A.B - B.B) <= 2);
					if (Step != 80 || !Probe.bArt)
					{
						TestTrue(FString::Printf(TEXT("B2_Window at %d%%: %s is thin-line #907854 in the client (%d,%d,%d)"), Step, Probe.Name, A.R, A.G, A.B), IsThinLine(A));
						TestTrue(FString::Printf(TEXT("B2_Window at %d%%: %s is thin-line #907854 in the reference (%d,%d,%d)"), Step, Probe.Name, B.R, B.G, B.B), IsThinLine(B));
					}
				}
			}
			else if (N.StartsWith(TEXT("menu")))
			{
				for (const TSharedPtr<SPersonalUIMenuRow>& Row : StaticCastSharedPtr<SPersonalUIMenu>(Piece.Widget)->GetRows())
				{
					Inset(RectOf(Row), 6, 4, 26, 4);
				}
			}
			else if (N == TEXT("tooltip"))
			{
				for (const FVector2f Band : {FVector2f(8.f, 32.f), FVector2f(30.f, 51.f), FVector2f(57.f, 80.f)})
				{
					TextAreas.Add(FIntRect(C.Min.X + Css(12.f) - 2, C.Min.Y + Css(Band.X), C.Max.X - Css(12.f) + 2, C.Min.Y + Css(Band.Y)));
				}
			}
			else if (N.StartsWith(TEXT("heading")))
			{
				const FString Name = N == TEXT("heading") ? TEXT("Ratings") : TEXT("Pack");
				const int32 W = PersonalUIFonts::WidthPx(Name, PersonalUIFonts::Section(), Step);
				TextAreas.Add(FIntRect(C.Min.X + Css(13.f), C.Min.Y - 3, C.Min.X + Css(15.f) + W + 4, C.Max.Y + 3));
			}
			else if (N == TEXT("slot_stack"))
			{
				TextAreas.Add(FIntRect(C.Max.X - Css(26.f), C.Max.Y - Css(17.f), C.Max.X, C.Max.Y));
			}
		}

		FPixelStats All;
		All.Add(Client, Reference, FIntRect(0, 0, Size.X, Size.Y), TextAreas);
		Summary.Add(FString::Printf(TEXT("%d | %.1f (%s) | %.2f, %.2f%% | client %dx%d, reference %dx%d"), Step, Worst, *WorstPiece, All.Mean(), All.Share(),
			Client.W, Client.H, Reference.W, Reference.H));
		AddInfo(Summary.Last());
		for (const TPair<FString, FIntRect>& Area : Areas)
		{
			FPixelStats Piece;
			Piece.Add(Client, Reference, Area.Value, TextAreas);
			Summary.Add(FString::Printf(TEXT("  %s: %.2f, %.2f%%"), *Area.Key, Piece.Mean(), Piece.Share()));
		}
	}
	Summary.Add(TEXT(""));
	Summary.Append(ThinLines);
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("B2_Window_summary.txt")));
	AddInfo(FString::Printf(TEXT("Pictures in %s"), *Out));
	return true;
}

// Scrolling (arrows, track, handle, wheel) stays in range; tabs select on release; a slot's press, move off, release does
// nothing and a drag starts only past the threshold; the menu acts on release and closes on Escape and a press outside; the
// wheel over a scroll box scrolls it and does not zoom the camera.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIControlsListsLogicTest, "ACE.Personal.UI.Controls.ListsLogic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIControlsListsLogicTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIControlsTests;
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT
	{
		PersonalUIScale::SetTestStep(0);
	};
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();

	// Scrollbar: 200 of 1000 in view, steps of 50, 300 px long (a 272 px track between the 14 px arrows).
	{
		TArray<float> Reports;
		const TSharedRef<SPersonalUIScrollbar> Bar = SNew(SPersonalUIScrollbar).ContentSize(1000.f).ViewSize(200.f).StepSize(50.f)
			.OnScrolled(FOnPersonalUIValue::CreateLambda([&Reports](float V) { Reports.Add(V); }));
		const FGeometry BarGeometry = FGeometry::MakeRoot(FVector2f(14.f, 300.f), FSlateLayoutTransform());
		FArrangedChildren Arranged(EVisibility::Visible);
		Bar->ArrangeChildren(BarGeometry, Arranged);
		TestEqual(TEXT("Scrollbar: three parts arranged"), Arranged.Num(), 3);
		TestEqual(TEXT("Scrollbar: handle 54 px long on a 272 px track (200 of 1000)"), Bar->ThumbPx(272).Y, 54);
		TestEqual(TEXT("Scrollbar: handle at the start"), Bar->ThumbPx(272).X, 0);

		FMouse Down(Bar->GetEndCap().ToSharedRef(), FVector2f(14.f, 14.f));
		FMouse Up(Bar->GetStartCap().ToSharedRef(), FVector2f(14.f, 14.f));
		Down.MoveOn();
		TestEqual(TEXT("Scroll arrow: hover"), Bar->GetEndCap()->GetPieceName(), FName(TEXT("scroll_cap_down_hover")));
		Down.Down();
		TestEqual(TEXT("Scroll arrow: held"), Bar->GetEndCap()->GetPieceName(), FName(TEXT("scroll_cap_down_held")));
		TestEqual(TEXT("Scroll arrow: no step while held"), Bar->GetOffset(), 0.f);
		Down.Up();
		TestEqual(TEXT("Scroll arrow: a release over it steps"), Bar->GetOffset(), 50.f);
		Down.PressMoveOffRelease();
		TestEqual(TEXT("Scroll arrow: press, move off, release does nothing"), Bar->GetOffset(), 50.f);
		Up.Click();
		TestEqual(TEXT("Scroll arrow up: back to 0"), Bar->GetOffset(), 0.f);
		Up.Click();
		TestEqual(TEXT("Scroll arrow up: stays at 0"), Bar->GetOffset(), 0.f);
		TestEqual(TEXT("Scrollbar: two changes reported"), Reports.Num(), 2);
		for (int32 I = 0; I < 30; ++I)
		{
			Down.Click();
		}
		TestEqual(TEXT("Scroll arrow down: stops at the end (800)"), Bar->GetOffset(), 800.f);
		TestEqual(TEXT("Scrollbar: handle at the end"), Bar->ThumbPx(272).X, 272 - 54);
		TestEqual(TEXT("Scroll arrows: chain pieces"), SPersonalUIScrollCap::PieceName(true, true, true, ELook::Ready), FName(TEXT("hscroll_chain_cap_right_ready")));

		// The track pages toward the press; the arrows' own ends do nothing.
		Bar->ScrollTo(0.f);
		Bar->PressTrackAt(250.f);
		TestEqual(TEXT("Scroll track: a press below the handle pages down"), Bar->GetOffset(), 200.f);
		Bar->PressTrackAt(20.f);
		TestEqual(TEXT("Scroll track: a press above the handle pages up"), Bar->GetOffset(), 0.f);
		Bar->PressTrackAt(5.f);
		TestEqual(TEXT("Scroll track: a press on an arrow's place does not page"), Bar->GetOffset(), 0.f);
		for (int32 I = 0; I < 10; ++I)
		{
			Bar->PressTrackAt(290.f - 14.f);
		}
		TestEqual(TEXT("Scroll track: pages stop at the end"), Bar->GetOffset(), 800.f);

		// The handle drags; held while dragging, also off it; stays in range.
		Bar->ScrollTo(0.f);
		FMouse Thumb(Bar->GetThumb().ToSharedRef(), FVector2f(14.f, 54.f));
		Thumb.MoveOn();
		TestEqual(TEXT("Scroll handle: hover"), Bar->GetThumb()->GetPieceName(), FName(TEXT("scroll_thumb_hover")));
		Thumb.Down();
		TestEqual(TEXT("Scroll handle: held"), Bar->GetThumb()->GetPieceName(), FName(TEXT("scroll_thumb_held")));
		Bar->GetThumb()->OnMouseMove(Thumb.Geometry, Thumb.Event(EKeys::Invalid, Thumb.On + FVector2D(0.0, 109.0)));
		TestEqual(TEXT("Scroll handle: half the room dragged is half the content"), Bar->GetOffset(), 400.f);
		Bar->GetThumb()->OnMouseMove(Thumb.Geometry, Thumb.Event(EKeys::Invalid, Thumb.On + FVector2D(300.0, 2000.0)));
		TestEqual(TEXT("Scroll handle: dragged past the end stops there"), Bar->GetOffset(), 800.f);
		TestEqual(TEXT("Scroll handle: still held off the bar"), Bar->GetThumb()->GetThumbLook(), ELook::Held);
		Bar->GetThumb()->OnMouseMove(Thumb.Geometry, Thumb.Event(EKeys::Invalid, Thumb.On - FVector2D(0.0, 2000.0)));
		TestEqual(TEXT("Scroll handle: dragged past the start stops there"), Bar->GetOffset(), 0.f);
		Bar->GetThumb()->OnMouseButtonUp(Thumb.Geometry, Thumb.Event(EKeys::LeftMouseButton, Thumb.Off));
		TestEqual(TEXT("Scroll handle: ready after the release off it"), Bar->GetThumb()->GetThumbLook(), ELook::Ready);

		// The wheel steps; the bar uses the wheel only while there is something to scroll.
		TestTrue(TEXT("Scrollbar wheel: handled"), Bar->OnMouseWheel(BarGeometry, Wheel(-1.f)).IsEventHandled());
		TestEqual(TEXT("Scrollbar wheel: down one step"), Bar->GetOffset(), 50.f);
		Bar->OnMouseWheel(BarGeometry, Wheel(1.f));
		Bar->OnMouseWheel(BarGeometry, Wheel(1.f));
		TestEqual(TEXT("Scrollbar wheel: up stops at 0"), Bar->GetOffset(), 0.f);
		Bar->Tick(BarGeometry, 0.0, 0.f);
		TestTrue(TEXT("Scrollbar: marked for the wheel"), PersonalUIWheel::UsesWheel(*Bar));
		const TSharedRef<SPersonalUIScrollbar> Full = SNew(SPersonalUIScrollbar).ContentSize(100.f).ViewSize(200.f);
		Full->Tick(BarGeometry, 0.0, 0.f);
		TestFalse(TEXT("Scrollbar with nothing to scroll: not marked for the wheel"), PersonalUIWheel::UsesWheel(*Full));
		TestFalse(TEXT("Scrollbar with nothing to scroll: wheel not handled"), Full->OnMouseWheel(BarGeometry, Wheel(-1.f)).IsEventHandled());
		for (const TCHAR* Piece : {TEXT("scroll_track"), TEXT("scroll_cap_up_ready"), TEXT("scroll_thumb_held"), TEXT("scroll_thumb_ridges"), TEXT("scroll_chain_track_tile"),
			TEXT("scroll_chain_cap_down_hover"), TEXT("hscroll_track"), TEXT("hscroll_chain_thumb_ready"), TEXT("hscroll_thumb_ridges")})
		{
			Style.GetBrush(Piece);
			TestFalse(FString::Printf(TEXT("Scrollbar: %s read"), Piece), Style.IsFallback(Piece));
		}
	}

	// Scroll box with ten rows of 32 in 150: the wheel and the bar scroll it within range; a short list does not scroll.
	const TArray<FPersonalUIListItem> Ten = {{TEXT("A")}, {TEXT("B")}, {TEXT("C")}, {TEXT("D")}, {TEXT("E")}, {TEXT("F")}, {TEXT("G")}, {TEXT("H")}, {TEXT("I")}, {TEXT("J")}};
	{
		TArray<int32> Changes;
		TSharedPtr<SPersonalUIList> List;
		const TSharedRef<SPersonalUIScrollBox> Box = SNew(SPersonalUIScrollBox).WidthCss(300).HeightCss(150)
			[
				SAssignNew(List, SPersonalUIList).Items(Ten).Selected(1).OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([&Changes](int32 I) { Changes.Add(I); }))
			];
		Box->SlatePrepass(1.f);
		const FGeometry G = FGeometry::MakeRoot(FVector2f(300.f, 150.f), FSlateLayoutTransform());
		TestEqual(TEXT("Scroll box: 170 px to scroll"), Box->MaxOffsetPx(), 170.f);
		TestTrue(TEXT("Scroll box: wheel handled"), Box->OnMouseWheel(G, Wheel(-1.f)).IsEventHandled());
		TestEqual(TEXT("Scroll box: wheel down one row"), Box->GetOffsetPx(), 32.f);
		for (int32 I = 0; I < 10; ++I)
		{
			Box->OnMouseWheel(G, Wheel(-1.f));
		}
		TestEqual(TEXT("Scroll box: wheel stops at the end"), Box->GetOffsetPx(), 170.f);
		for (int32 I = 0; I < 10; ++I)
		{
			Box->OnMouseWheel(G, Wheel(1.f));
		}
		TestEqual(TEXT("Scroll box: wheel stops at the start"), Box->GetOffsetPx(), 0.f);
		Box->GetBar()->StepBy(1);
		TestEqual(TEXT("Scroll box: its bar's arrow scrolls it one row"), Box->GetOffsetPx(), 32.f);
		TestEqual(TEXT("Scroll box: the bar follows"), Box->GetBar()->GetOffset(), 32.f);
		Box->GetBar()->ScrollTo(5000.f);
		TestEqual(TEXT("Scroll box: the bar keeps it in range"), Box->GetOffsetPx(), 170.f);
		Box->Tick(G, 0.0, 0.f);
		TestTrue(TEXT("Scroll box: uses the wheel while it scrolls"), PersonalUIWheel::UsesWheel(*Box));

		// Rows: hover, held (text 1 css px lower), select on release; press, move off, release does nothing.
		FMouse Row(List->GetRows()[3].ToSharedRef(), FVector2f(286.f, 32.f));
		TestEqual(TEXT("List row: ready"), List->GetRows()[3]->GetPieceName(), FName(TEXT("row_ready")));
		TestEqual(TEXT("List row: the chosen row is selected"), List->GetRows()[1]->GetPieceName(), FName(TEXT("row_selected")));
		Row.MoveOn();
		TestEqual(TEXT("List row: hover"), List->GetRows()[3]->GetPieceName(), FName(TEXT("row_hover")));
		Row.Down();
		TestEqual(TEXT("List row: held"), List->GetRows()[3]->GetPieceName(), FName(TEXT("row_held")));
		TestTrue(TEXT("List row: held text lower"), List->GetRows()[3]->IsTextLowered());
		TestEqual(TEXT("List row: not selected while held"), List->GetSelected(), 1);
		Row.Up();
		TestEqual(TEXT("List row: selected on release"), List->GetSelected(), 3);
		FMouse Other(List->GetRows()[4].ToSharedRef(), FVector2f(286.f, 32.f));
		Other.PressMoveOffRelease();
		TestEqual(TEXT("List row: press, move off, release does nothing"), List->GetSelected(), 3);
		TestEqual(TEXT("List row: one change"), Changes.Num(), 1);

		const TSharedRef<SPersonalUIScrollBox> Short = SNew(SPersonalUIScrollBox).WidthCss(300).HeightCss(150)[SNew(SPersonalUIList).Items({{TEXT("A")}, {TEXT("B")}})];
		Short->SlatePrepass(1.f);
		Short->Tick(G, 0.0, 0.f);
		TestFalse(TEXT("Short scroll box: nothing to scroll"), Short->IsNeeded());
		TestFalse(TEXT("Short scroll box: does not use the wheel"), PersonalUIWheel::UsesWheel(*Short));
		TestFalse(TEXT("Short scroll box: wheel not handled"), Short->OnMouseWheel(G, Wheel(-1.f)).IsEventHandled());

		// Where the camera's zoom looks: over the long box the wheel is the box's, over the short one it goes to the camera.
		if (FSlateApplication::IsInitialized())
		{
			const TSharedRef<SPersonalUIScrollBox> Long = SNew(SPersonalUIScrollBox).WidthCss(300).HeightCss(150)[SNew(SPersonalUIList).Items(Ten)];
			const TSharedRef<SPersonalUIScrollBox> Few = SNew(SPersonalUIScrollBox).WidthCss(300).HeightCss(150)[SNew(SPersonalUIList).Items({{TEXT("A")}})];
			const TSharedRef<SConstraintCanvas> Canvas = SNew(SConstraintCanvas).Visibility(EVisibility::SelfHitTestInvisible);
			Canvas->AddSlot().Anchors(FAnchors(0.f, 0.f)).Offset(FMargin(50.f, 50.f, 300.f, 150.f)).Alignment(FVector2D(0.0, 0.0))[Long];
			Canvas->AddSlot().Anchors(FAnchors(0.f, 0.f)).Offset(FMargin(450.f, 50.f, 300.f, 150.f)).Alignment(FVector2D(0.0, 0.0))[Few];
			const TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(FVector2D(1000.0, 400.0));
			Window->SetContent(Canvas);
			PaintVirtual(Window);
			Long->Tick(Long->GetPaintSpaceGeometry(), 0.0, 0.f);
			Few->Tick(Few->GetPaintSpaceGeometry(), 0.0, 0.f);
			auto Path = [&Window](FVector2D Point) { return FWidgetPath(Window->GetHittestGrid().GetBubblePath(Point, 0.f, false)); };
			TestTrue(TEXT("Wheel: over a scroll box that scrolls it is the box's (no camera zoom)"), PersonalUIWheel::IsOverWheelPiece(Path(FVector2D(150.0, 100.0))));
			TestTrue(TEXT("Wheel: over that box's scrollbar too"), PersonalUIWheel::IsOverWheelPiece(Path(FVector2D(343.0, 120.0))));
			TestFalse(TEXT("Wheel: over a scroll box with nothing to scroll it zooms the camera"), PersonalUIWheel::IsOverWheelPiece(Path(FVector2D(550.0, 100.0))));
		}
	}

	// Tabs: only a tab that is not selected has hover and held; it becomes selected on release.
	{
		TArray<int32> Changes;
		const TSharedRef<SPersonalUITabs> Tabs = SNew(SPersonalUITabs).Tabs({TEXT("Allegiance"), TEXT("Fellowship"), TEXT("Friends")}).Selected(0)
			.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([&Changes](int32 I) { Changes.Add(I); }));
		const TSharedRef<SPersonalUITab> Tab1 = Tabs->GetTabs()[1].ToSharedRef();
		FMouse M(Tab1, FVector2f(120.f, 34.f));
		TestEqual(TEXT("Tab: ready"), Tab1->GetPieceName(), FName(TEXT("tab_ready")));
		M.MoveOn();
		TestEqual(TEXT("Tab: hover"), Tab1->GetPieceName(), FName(TEXT("tab_hover")));
		M.Down();
		TestEqual(TEXT("Tab: held"), Tab1->GetPieceName(), FName(TEXT("tab_held")));
		TestTrue(TEXT("Tab: held text lower"), Tab1->IsTextLowered());
		TestEqual(TEXT("Tab: not selected while held"), Tabs->GetSelected(), 0);
		M.Up();
		TestEqual(TEXT("Tab: selected on release"), Tabs->GetSelected(), 1);
		TestEqual(TEXT("Tab: the selected look"), Tab1->GetPieceName(), FName(TEXT("tab_selected")));
		FMouse M2(Tabs->GetTabs()[2].ToSharedRef(), FVector2f(120.f, 34.f));
		M2.PressMoveOffRelease();
		TestEqual(TEXT("Tab: press, move off, release does nothing"), Tabs->GetSelected(), 1);
		M.MoveOn();
		TestEqual(TEXT("Selected tab: no hover"), Tab1->GetLook(), ELook::Ready);
		M.Down();
		TestEqual(TEXT("Selected tab: no held"), Tab1->GetPieceName(), FName(TEXT("tab_selected")));
		M.Up();
		TestEqual(TEXT("Tab: one change"), Changes.Num() == 1 && Changes[0] == 1, true);
		TestEqual(TEXT("Section tab: hover piece"), SPersonalUITab::PieceName(true, false, ELook::Hover), FName(TEXT("tab_section_hover")));
		TestEqual(TEXT("Section tab: selected piece"), SPersonalUITab::PieceName(true, true, ELook::Ready), FName(TEXT("tab_section_selected")));
		for (const TCHAR* Piece : {TEXT("tab_ready"), TEXT("tab_selected"), TEXT("tab_section_held"), TEXT("tab_line")})
		{
			Style.GetBrush(Piece);
			TestFalse(FString::Printf(TEXT("Tabs: %s read"), Piece), Style.IsFallback(Piece));
		}
	}

	// Item slot: acts on release over it; press, move off, release does nothing; a drag starts only past the threshold and then
	// does not act; a right click reports its point; disabled: no hover, never acts.
	{
		int32 Acts = 0, Drags = 0, Rights = 0;
		const TSharedRef<SPersonalUIItemSlot> Slot = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled)
			.TooltipTitle(FText::FromString(TEXT("Pyreal Mote")))
			.OnClicked(FSimpleDelegate::CreateLambda([&Acts] { ++Acts; }))
			.OnDragStarted(FSimpleDelegate::CreateLambda([&Drags] { ++Drags; }))
			.OnRightClicked(FOnPersonalUIPoint::CreateLambda([&Rights](FVector2D) { ++Rights; }));
		FMouse M(Slot, FVector2f(40.f, 40.f));
		TestEqual(TEXT("Slot: ready"), Slot->GetPieceName(), FName(TEXT("slot_filled_ready")));
		M.MoveOn();
		TestEqual(TEXT("Slot: hover"), Slot->GetPieceName(), FName(TEXT("slot_filled_hover")));
		M.Down();
		TestEqual(TEXT("Slot: held"), Slot->GetPieceName(), FName(TEXT("slot_filled_held")));
		TestEqual(TEXT("Slot: icon 1 css px lower while held"), Slot->GetContentOffsetPx(), 1);
		M.Up();
		TestEqual(TEXT("Slot: acts once on release"), Acts, 1);
		TestEqual(TEXT("Slot: icon back up"), Slot->GetContentOffsetPx(), 0);
		M.PressMoveOffRelease();
		TestEqual(TEXT("Slot: press, move off, release does nothing"), Acts, 1);
		// Moving off that far while held was a drag of its own.
		TestEqual(TEXT("Slot: moving off while held starts a drag"), Drags, 1);
		Drags = 0;
		const int32 Threshold = SPersonalUIItemSlot::DragThresholdPx();
		TestEqual(TEXT("Slot: the drag threshold is 4 css px"), Threshold, 4);
		M.MoveOn();
		M.Down();
		Slot->OnMouseMove(M.Geometry, M.Event(EKeys::Invalid, M.On + FVector2D(Threshold - 1, 0.0)));
		TestFalse(TEXT("Slot: a move under the threshold is no drag"), Slot->IsDragging());
		M.Up();
		TestEqual(TEXT("Slot: and still a click"), Acts, 2);
		M.Down();
		Slot->OnMouseMove(M.Geometry, M.Event(EKeys::Invalid, M.On + FVector2D(Threshold + 2, 0.0)));
		TestTrue(TEXT("Slot: a move past the threshold starts a drag"), Slot->IsDragging());
		Slot->OnMouseMove(M.Geometry, M.Event(EKeys::Invalid, M.On + FVector2D(Threshold + 8, 3.0)));
		TestEqual(TEXT("Slot: the drag is reported once"), Drags, 1);
		TestEqual(TEXT("Slot: no held look while dragging"), Slot->GetPieceName(), FName(TEXT("slot_filled_hover")));
		M.Up();
		TestEqual(TEXT("Slot: a drag does not act on release"), Acts, 2);
		Slot->OnMouseButtonDown(M.Geometry, M.Event(EKeys::RightMouseButton));
		Slot->OnMouseButtonUp(M.Geometry, M.Event(EKeys::RightMouseButton));
		TestEqual(TEXT("Slot: a right click reports its point"), Rights, 1);
		TestEqual(TEXT("Slot: a right click does not act"), Acts, 2);
		Slot->ShowTooltip(FVector2D(100.0, 100.0));
		TestTrue(TEXT("Slot: tooltip shown"), Slot->GetAnchor()->IsOpen() && !Slot->GetAnchor()->IsMenuOpen());
		M.Down();
		TestFalse(TEXT("Slot: a press hides the tooltip"), Slot->GetAnchor()->IsOpen());
		M.Up();

		int32 DisabledActs = 0;
		const TSharedRef<SPersonalUIItemSlot> Off = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Empty).OnClicked(FSimpleDelegate::CreateLambda([&DisabledActs] { ++DisabledActs; }));
		Off->SetEnabled(false);
		FMouse D(Off, FVector2f(40.f, 40.f));
		D.MoveOn();
		TestEqual(TEXT("Disabled slot: no hover"), Off->GetPieceName(), FName(TEXT("slot_empty_ready")));
		D.Click();
		TestEqual(TEXT("Disabled slot: never acts"), DisabledActs, 0);
		for (const TCHAR* Piece : {TEXT("slot_empty_held"), TEXT("slot_equip_hover"), TEXT("slot_selected"), TEXT("slot_protected"), TEXT("slot_drop")})
		{
			Style.GetBrush(Piece);
			TestFalse(FString::Printf(TEXT("Slot: %s read"), Piece), Style.IsFallback(Piece));
		}
	}

	// Right-click menu: a row acts on release and closes the menu; a submenu opens on hover, to the right; Escape and a press
	// outside close it.
	{
		int32 Examined = 0, Moved = 0, Closes = 0;
		auto Items = [&]
		{
			FPersonalUIMenuItem Examine, Move, Main, Protect;
			Examine.Text = TEXT("Examine");
			Examine.OnPicked = FSimpleDelegate::CreateLambda([&Examined] { ++Examined; });
			Main.Text = TEXT("Main Pack");
			Main.OnPicked = FSimpleDelegate::CreateLambda([&Moved] { ++Moved; });
			Move.Text = TEXT("Move to Pack");
			Move.Sub = {Main};
			Protect.Text = TEXT("Protect Items");
			return TArray<FPersonalUIMenuItem>{Examine, Move, Protect};
		};
		const TSharedRef<SPersonalUIMenu> Menu = SNew(SPersonalUIMenu).Items(Items()).OnClose(FSimpleDelegate::CreateLambda([&Closes] { ++Closes; }));
		TestEqual(TEXT("Menu: 88 px high (three rows and the frame)"), Menu->SizePx().Y, 88);
		TestEqual(TEXT("Menu: 154 px wide (150 and the frame)"), Menu->SizePx().X, 154);
		FMouse Row0(Menu->GetRows()[0].ToSharedRef(), FVector2f(150.f, 28.f));
		Row0.MoveOn();
		TestEqual(TEXT("Menu row: hover"), Menu->GetRows()[0]->GetPieceName(), FName(TEXT("menu_row_hover")));
		Row0.Down();
		TestEqual(TEXT("Menu row: held"), Menu->GetRows()[0]->GetPieceName(), FName(TEXT("menu_row_held")));
		TestEqual(TEXT("Menu row: nothing while held"), Examined, 0);
		Row0.Up();
		TestEqual(TEXT("Menu row: acts on release"), Examined, 1);
		TestEqual(TEXT("Menu row: and the menu asks to close"), Closes, 1);
		FMouse Row2(Menu->GetRows()[2].ToSharedRef(), FVector2f(150.f, 28.f));
		Row2.PressMoveOffRelease();
		TestEqual(TEXT("Menu row: press, move off, release does nothing"), Closes, 1);
		FMouse Row1(Menu->GetRows()[1].ToSharedRef(), FVector2f(150.f, 28.f));
		Row1.MoveOn();
		TestTrue(TEXT("Menu: hovering a submenu row opens it"), Menu->GetSub().IsValid() && Menu->GetSubIndex() == 1);
		Row1.MoveOff();
		TestEqual(TEXT("Menu: the row of the open submenu keeps its hover look"), Menu->GetRows()[1]->GetRowLook(), ELook::Hover);
		Row1.Click();
		TestEqual(TEXT("Menu: a submenu row does not close the menu"), Closes, 1);
		if (TestTrue(TEXT("Menu: submenu open"), Menu->GetSub().IsValid() && Menu->GetSub()->GetRows().Num() == 1))
		{
			FMouse Sub(Menu->GetSub()->GetRows()[0].ToSharedRef(), FVector2f(150.f, 28.f));
			Sub.Click();
			TestEqual(TEXT("Submenu row: acts on release"), Moved, 1);
			TestEqual(TEXT("Submenu row: closes the whole menu"), Closes, 2);
		}
		Row0.MoveOn();
		TestFalse(TEXT("Menu: hovering another row closes the submenu"), Menu->GetSub().IsValid());
		TestEqual(TEXT("Green menu row: hover piece"), SPersonalUIMenuRow::PieceName(true, ELook::Hover), FName(TEXT("menu_green_row_hover")));
		const TSharedRef<SPersonalUIMenu> Green = SNew(SPersonalUIMenu).bGreen(true).Items(Items());
		TestEqual(TEXT("Green menu: 96 px high"), Green->SizePx().Y, 96);
		TestEqual(TEXT("Green menu: 158 px wide"), Green->SizePx().X, 158);

		// In its anchor: Escape (the new interface's order) and a press outside close it; a tooltip closes on any press.
		const TSharedRef<SPersonalUIPopupAnchor> Anchor = SNew(SPersonalUIPopupAnchor)[SNew(SBox).WidthOverride(40.f).HeightOverride(40.f)];
		{
			const bool bWasActive = FPersonalNewInterface::IsActive();
			FPersonalNewInterface::SetActive(true);
			ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
			Anchor->Open(SNew(SPersonalUIMenu).Items(Items()), FVector2D(100.0, 100.0), true);
			TestTrue(TEXT("Menu: open in its anchor"), Anchor->IsMenuOpen());
			TestTrue(TEXT("Menu: Escape in the game closes it first"), FPersonalNewInterface::HandleEscape(false));
			TestFalse(TEXT("Menu: closed by Escape"), Anchor->IsOpen());
			TestFalse(TEXT("Menu: nothing left for Escape"), FPersonalNewInterface::HandleEscape(false));
		}
		Anchor->Open(SNew(SPersonalUIMenu).Items(Items()), FVector2D(100.0, 100.0), true);
		PersonalUIControls::HandlePressAt(FVector2D(5000.0, 5000.0));
		TestFalse(TEXT("Menu: a press outside closes it"), Anchor->IsOpen());
		Anchor->Open(SNew(SPersonalUITooltip).Title(FText::FromString(TEXT("Strength"))), FVector2D(100.0, 100.0), false);
		PersonalUIControls::HandlePressAt(FVector2D(100.0, 100.0));
		TestFalse(TEXT("Tooltip: closes on any press"), Anchor->IsOpen());
		const FSlateRect Screen(0.f, 0.f, 1000.f, 800.f);
		TestTrue(TEXT("Menu place: at the point"), SPersonalUIPopupAnchor::Place(FVector2D(100.0, 100.0), FVector2D(154.0, 88.0), Screen).Equals(FVector2D(100.0, 100.0)));
		TestTrue(TEXT("Menu place: left of the point at the right edge"), SPersonalUIPopupAnchor::Place(FVector2D(950.0, 100.0), FVector2D(154.0, 88.0), Screen).Equals(FVector2D(796.0, 100.0)));
		TestTrue(TEXT("Menu place: above the point at the bottom"), SPersonalUIPopupAnchor::Place(FVector2D(100.0, 780.0), FVector2D(154.0, 88.0), Screen).Equals(FVector2D(100.0, 692.0)));
		for (const TCHAR* Piece : {TEXT("menu_frame"), TEXT("menu_green_frame"), TEXT("menu_row_ready"), TEXT("menu_green_row_held"), TEXT("menu_arrow"), TEXT("tooltip"),
			TEXT("rule"), TEXT("rule_gem"), TEXT("heading_marker"), TEXT("heading_line"), TEXT("hairline"), TEXT("list_box"), TEXT("row_held")})
		{
			Style.GetBrush(Piece);
			TestFalse(FString::Printf(TEXT("Menus and rules: %s read"), Piece), Style.IsFallback(Piece));
		}
	}
	return true;
}
// 2026-11-27 (gvbz): a scroll box shows its bar only when there is something to scroll; without it the rows and a selected row's
// highlight run the box's whole inside, with it they end at the bar. At every step: a list that fits (three rows) and one that does
// not (twelve), laid out up to the bar on a canvas that follows the width it is given (as the pages build their lists). The rows'
// width from the layout; with a renderer, the selected row's highlight at the box's inner right edge (or at the bar).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIControlsListWidthTest, "ACE.Personal.UI.Controls.ListWidth",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIControlsListWidthTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIControlsTests;
	FPersonalUIStyle::SetDataDirForTests(FString());
	ON_SCOPE_EXIT
	{
		PersonalUIScale::SetTestStep(0);
	};
	const bool bPictures = !GUsingNullRHI && FApp::CanEverRender();
	TArray<FString> Summary;
	Summary.Add(TEXT("step | rows | bar | box px | row px | highlight at the inside's right edge"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		for (const int32 NumRows : {3, 12})
		{
			const FString At = FString::Printf(TEXT("%d%%, %d rows"), Step, NumRows);
			const int32 BoxW = PersonalUISizes::CssPx(300.f, Step), BoxH = PersonalUISizes::CssPx(200.f, Step);
			const int32 Bar = SPersonalUIScrollbar::ThicknessPx();
			const int32 ContentW = BoxW - Bar;
			const TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
			Content->SetFollowWidth(true);
			TArray<TSharedRef<SPersonalUIListRow>> Rows;
			for (int32 I = 0; I < NumRows; ++I)
			{
				const TSharedRef<SPersonalUIListRow> Row = SNew(SPersonalUIListRow).Text(FText::FromString(FString::Printf(TEXT("Row %d"), I + 1))).bSelected(I == 1);
				Rows.Add(Row);
				Content->Add(Row, FIntRect(0, PersonalUISizes::CssPx(32.f * I, Step), ContentW, PersonalUISizes::CssPx(32.f * (I + 1), Step)));
			}
			Content->SetSizePx(FIntPoint(ContentW, PersonalUISizes::CssPx(32.f * NumRows, Step)));
			const TSharedRef<SPersonalUIScrollBox> Box = SNew(SPersonalUIScrollBox).WidthCss(300).HeightCss(200).StepCss(32)[Content];
			Box->SlatePrepass(1.f);
			const bool bNeeded = Box->IsNeeded();
			TestEqual(At + TEXT(": the bar only when there is something to scroll"), bNeeded, NumRows * 32 > 200);
			// The canvas at the width the box gives it: the inside without the bar, or up to it.
			const int32 Given = BoxW - (bNeeded ? Bar : 0);
			const FIntRect R = Content->RectAtWidth(1, Given);
			TestEqual(At + TEXT(": the row starts at the box's left"), R.Min.X, 0);
			TestEqual(At + (bNeeded ? TEXT(": the row ends at the bar") : TEXT(": the row runs the box's whole inside")), R.Width(), Given);
			FString Highlight = TEXT("-");
			if (bPictures)
			{
				const TSharedRef<SWidget> Root = OnGround(SNew(SBox).Padding(PersonalUIScale::Units(PersonalUISizes::CssPx(20.f, Step)))[Box]);
				const FIntPoint Size(BoxW + PersonalUISizes::CssPx(60.f, Step), BoxH + PersonalUISizes::CssPx(60.f, Step));
				Render(Root, Size);
				const FPicture Pic = Render(Root, Size);
				const FIntRect B = RectOf(Box), Sel = RectOf(Rows[1]), Plain = RectOf(Rows[0]);
				TestEqual(At + TEXT(": the selected row as wide as the layout says"), Sel.Width(), Given);
				// The selected row's ground (row_selected, lit) against a row that is not selected, 3 px in from where the rows end.
				const int32 X = B.Min.X + Given - 3;
				auto Luma = [&Pic](int32 PX, int32 PY) { const FColor C = Pic.At(PX, PY); return 0.299f * C.R + 0.587f * C.G + 0.114f * C.B; };
				float Lit = 0.f, Dark = 0.f;
				for (int32 K = 0; K < 3; ++K)
				{
					Lit += Luma(X, Sel.Min.Y + Sel.Height() / 4 + K);
					Dark += Luma(X, Plain.Min.Y + Plain.Height() / 4 + K);
				}
				const bool bLit = Lit / 3.f > Dark / 3.f + 8.f;
				TestTrue(At + FString::Printf(TEXT(": the highlight reaches where the rows end (lit %.1f, a plain row %.1f)"), Lit / 3.f, Dark / 3.f), bLit);
				Highlight = FString::Printf(TEXT("%s (%.1f against %.1f)"), bLit ? TEXT("yes") : TEXT("no"), Lit / 3.f, Dark / 3.f);
				SavePng(PictureDir() / FString::Printf(TEXT("ListWidth/%d_%drows.png"), Step, NumRows), Pic);
			}
			Summary.Add(FString::Printf(TEXT("%d | %d | %s | %d | %d | %s"), Step, NumRows, bNeeded ? TEXT("yes") : TEXT("no"), BoxW, R.Width(), *Highlight));
			AddInfo(Summary.Last());
		}
	}
	if (bPictures)
	{
		FFileHelper::SaveStringArrayToFile(Summary, *(PictureDir() / TEXT("ListWidth/Summary.txt")));
	}
	return true;
}
// 2026-11-28 (gvbz): the spacing rule in one place. A page's content area is its body less 16 css px on all four sides; its bottom
// line is where every filling box ends. Per section and step: the body (the window's inside, 872 by 692 css px, less the tab rows),
// the line 16 css px (rounded) above the body's foot, and the boxes' heights the pages take from it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIControlsPageAreaTest, "ACE.Personal.UI.Controls.PageArea",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIControlsPageAreaTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("The main menu window's inside with the thin frame: 872 css px wide"), PersonalUIMenu::InsideWidthCss, 872.f);
	TestEqual(TEXT("The main menu window's inside with the thin frame: 692 css px high"), PersonalUIMenu::InsideHeightCss, 692.f);
	const FPersonalUIPageArea Card = FPersonalUIPageArea::ForBody(872.f, 614.f);
	TestEqual(TEXT("The card: the content area 68 to 908 across (16 to 856 in the body)"), FVector2D(Card.Left(), Card.Right()), FVector2D(16.0, 856.0));
	TestEqual(TEXT("The card: 146 to 728 down (16 to 598 in the body)"), FVector2D(Card.Top(), Card.Bottom()), FVector2D(16.0, 598.0));
	TestEqual(TEXT("The card: Friends, Squelch, Contracts, Information 582"), Card.FillTo(16.f), 582.f);
	TestEqual(TEXT("The card: Titles, Spellbook, Vassals, Fellows 554"), Card.FillTo(44.f), 554.f);
	TestEqual(TEXT("The card: Skills' list 428 (the box 140 under it, 14 between)"), Card.FillTo(16.f) - 154.f, 428.f);
	TestEqual(TEXT("The card: Backpack 110 to 728 down (16 to 634 in its 650 css px body)"), FPersonalUIPageArea::ForBody(872.f, 650.f).Bottom(), 634.f);
	TArray<FString> Lines = {TEXT("step | section | body px | bottom line px | 16 css px")};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		for (int32 Section = 0; Section < PersonalUIMenu::Sections().Num(); ++Section)
		{
			const FIntPoint Body = FPersonalUIPageArea::SectionBodyPx(Section, Step);
			const FPersonalUIPageArea Area = FPersonalUIPageArea::ForSection(Section, Step);
			const FString At = FString::Printf(TEXT("%d%% %s"), Step, *PersonalUIMenu::SectionName(Section));
			TestEqual(At + TEXT(": the body is the inside less the rows"), Body, FIntPoint(PersonalUISizes::CssPx(872.f, Step), PersonalUISizes::CssPx(692.f, Step) - PersonalUIMenu::RowsPx(Section, Step)));
			const int32 Line = PersonalUISizes::CssPx(Area.Bottom(), Step);
			TestEqual(At + TEXT(": the bottom line 16 css px above the body's foot"), Line, Body.Y - PersonalUISizes::CssPx(16.f, Step));
			TestEqual(At + TEXT(": a box from 44 css px fills to the line"), PersonalUISizes::CssPx(44.f + Area.FillTo(44.f), Step), Line);
			TestEqual(At + TEXT(": the same from the body in pixels"), PersonalUISizes::CssPx(FPersonalUIPageArea::ForBodyPx(Body, Step).Bottom(), Step), Line);
			Lines.Add(FString::Printf(TEXT("%d | %s | %dx%d | %d | %d"), Step, *PersonalUIMenu::SectionName(Section), Body.X, Body.Y, Line, PersonalUISizes::CssPx(16.f, Step)));
		}
	}
	for (const FString& L : Lines)
	{
		AddInfo(L);
	}
	return true;
}

// 2026-11-28 (gvbz): every table's head row looks the same (PersonalUITableHead): no ground of its own (the table's ground behind
// it while the table has rows, nothing when it is empty: no band), the 1 css px thin-line under it over the table's full width (no
// 2 css px gold rule), and it stays over the rows scrolled under it. At every step: a table of six rows, scrolled by two, and an
// empty one, in a scroll box with the head added on top, as the pages build them.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIControlsTableHeadTest, "ACE.Personal.UI.Controls.TableHead",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIControlsTableHeadTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIControlsTests;
	FPersonalUIStyle::SetDataDirForTests(FString());
	ON_SCOPE_EXIT
	{
		PersonalUIScale::SetTestStep(0);
	};
	TestEqual(TEXT("The head row is a table row: the line and 8"), PersonalUITableHead::HeightCss(), float(PersonalUISizes::TextLineCss) + 8.f);
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer: the head's pixels are left to the -RenderOffscreen run."));
		return true;
	}
	auto Near = [](const FColor& C, const FColor& Want, int32 Tol)
	{
		return FMath::Abs(int32(C.R) - Want.R) <= Tol && FMath::Abs(int32(C.G) - Want.G) <= Tol && FMath::Abs(int32(C.B) - Want.B) <= Tol;
	};
	const FColor ThinLine(0x90, 0x78, 0x54), TableGround(0x07, 0x07, 0x08), Backdrop(0x30, 0x30, 0x34);
	TArray<FString> Summary = {TEXT("step | rows | the line (px high, samples on thin-line) | over it | behind the head")};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		for (const int32 NumRows : {6, 0})
		{
			const FString At = FString::Printf(TEXT("%d%%, %d rows"), Step, NumRows);
			const float RowCss = PersonalUITableHead::HeightCss();
			const int32 BoxW = PersonalUISizes::CssPx(300.f, Step), BoxH = PersonalUISizes::CssPx(4.f * RowCss, Step);
			const int32 HeadH = PersonalUISizes::CssPx(RowCss, Step), ContentH = PersonalUISizes::CssPx(RowCss * (1 + NumRows), Step);
			const bool bBar = ContentH > BoxH;
			const int32 ContentW = BoxW - (bBar ? SPersonalUIScrollbar::ThicknessPx() : 0);
			// The rows: the table's ground under them, every other one lighter (as a selected row), from under the head.
			const TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
			for (int32 I = 0; I < NumRows; ++I)
			{
				static const FSlateColorBrush Ground(FLinearColor::FromSRGBColor(FColor(0x07, 0x07, 0x08)));
				static const FSlateColorBrush Lit(FLinearColor::FromSRGBColor(FColor(0x60, 0x60, 0x60)));
				Content->Add(SNew(SBorder).BorderImage(I % 2 ? &Lit : &Ground).Padding(0.f),
					FIntRect(0, PersonalUISizes::CssPx(RowCss * (1 + I), Step), ContentW, PersonalUISizes::CssPx(RowCss * (2 + I), Step)));
			}
			Content->SetSizePx(FIntPoint(ContentW, ContentH));
			const TSharedRef<SPersonalUIScrollBox> Box = SNew(SPersonalUIScrollBox).WidthCss(300).HeightCss(FMath::RoundToInt(4.f * RowCss)).StepCss(int32(RowCss))[Content];
			TArray<TSharedPtr<SWidget>> Texts;
			const FPersonalUITableColumn Columns[] = {{TEXT("A"), 0.f, 150.f}, {TEXT("B"), 150.f, float(ContentW) * 100.f / float(Step), HAlign_Right}};
			const TSharedRef<SWidget> Head = PersonalUITableHead::Make(Columns, ContentW, NumRows > 0, Step, Texts);
			const int32 Pad = PersonalUISizes::CssPx(20.f, Step);
			const TSharedRef<SPersonalUIPxCanvas> Page = SNew(SPersonalUIPxCanvas);
			Page->Add(Box, FIntRect(Pad, Pad, Pad + BoxW, Pad + BoxH));
			Page->AddOnTop(Head, FIntRect(Pad, Pad, Pad + ContentW, Pad + HeadH));
			Page->SetSizePx(FIntPoint(BoxW + 2 * Pad, BoxH + 2 * Pad));
			const FIntPoint Size(BoxW + 2 * Pad, BoxH + 2 * Pad);
			TestEqual(At + TEXT(": a text box per column"), Texts.Num(), 2);
			Box->SlatePrepass(1.f);
			Box->SetOffsetPx(float(PersonalUISizes::CssPx(2.f * RowCss, Step)));
			const FPicture Pic = Render(OnGround(Page), Size);
			SavePng(PictureDir() / FString::Printf(TEXT("TableHead/%d_%drows.png"), Step, NumRows), Pic);
			// The line: thin-line over the whole width, 1 css px high (the outline's pixels at the step).
			const int32 LinePx = PersonalUITableHead::LinePx(Step);
			int32 OnLine = 0, Samples = 0;
			for (int32 X = Pad; X < Pad + ContentW; ++X)
			{
				for (int32 K = 1; K <= LinePx; ++K)
				{
					++Samples;
					OnLine += Near(Pic.At(X, Pad + HeadH - K), ThinLine, 2) ? 1 : 0;
				}
			}
			TestEqual(At + TEXT(": the line is thin-line over the table's full width"), OnLine, Samples);
			const FColor Over = Pic.At(Pad + ContentW / 2, Pad + HeadH - LinePx - 1);
			TestFalse(At + TEXT(": the line is 1 css px (the row over it is not the line)"), Near(Over, ThinLine, 24));
			// Behind the head, away from its texts (in the middle of the first column, at the line's height less 3).
			const FColor Behind = Pic.At(Pad + ContentW / 4, Pad + HeadH - LinePx - 3);
			if (NumRows > 0)
			{
				TestTrue(At + FString::Printf(TEXT(": the table's ground behind the head, the rows scrolled under it hidden (%02x%02x%02x)"), Behind.R, Behind.G, Behind.B),
					Near(Behind, TableGround, 2));
			}
			else
			{
				TestTrue(At + FString::Printf(TEXT(": an empty table: no ground behind the head, no band (%02x%02x%02x)"), Behind.R, Behind.G, Behind.B), !Near(Behind, TableGround, 4));
			}
			Summary.Add(FString::Printf(TEXT("%d | %d | %d px, %d of %d | %02x%02x%02x | %02x%02x%02x"), Step, NumRows, LinePx, OnLine, Samples, Over.R, Over.G, Over.B, Behind.R, Behind.G, Behind.B));
			AddInfo(Summary.Last());
		}
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(PictureDir() / TEXT("TableHead/Summary.txt")));
	return true;
}
#endif

