// New interface (2026-12-11): Interface Scale from 80 to 120% in steps of 1%, the made steps, the resample and the frames.
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/ScopeExit.h"
#include "ACECharacterOptions.h"
#include "ACEInputBindings.h"
#include "ACERuntimeOptions.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/HittestGrid.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUISlotGrid.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Slate/SceneViewport.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUIResample.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PersonalUIScaleTests
{
	/** -PersonalUITheme="<Personal\UI_Theme\Client>", or empty. */
	FString ThemeDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUITheme="), Dir) ? Dir : FString();
	}

	struct FStepScope
	{
		~FStepScope()
		{
			PersonalUIScale::SetTestStep(0);
		}
	};

	/** The pictures of kind image that are resampled between the made steps (every one but heading_line). */
	TArray<FName> ResampledPieces()
	{
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		TArray<FName> Out;
		for (const FName& Name : Style.PieceNames())
		{
			const FPersonalUIStyle::FPiece* Piece = Style.FindPiece(Name);
			if (Piece && FPersonalUIStyle::IsResampledKind(*Piece))
			{
				Out.Add(Name);
			}
		}
		Out.Sort(FNameLexicalLess());
		return Out;
	}

	/** Config (or another Settings page) in a main menu window on the desk, in a real Slate window with a game viewport, with a settings file of its own, at 100%. */
	struct FConfigScene
	{
		class FGameViewport : public ISlateViewport
		{
		public:
			int32 Keys = 0;
			virtual FIntPoint GetSize() const override { return FIntPoint(1400, 1000); }
			virtual FSlateShaderResource* GetViewportRenderTargetTexture() const override { return nullptr; }
			virtual bool RequiresVsync() const override { return false; }
			virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent&) override { ++Keys; return FReply::Handled(); }
		};

		FAutomationTestBase& Test;
		const FIntPoint Size = FIntPoint(1400, 1000);
		const TSharedRef<FGameViewport> Game = MakeShared<FGameViewport>();
		/** As in the game: the desk takes a new step (and gives its windows their size) at its own tick, after Slate's layout. */
		bool bDeskLate = false;
		FString Id;
		const EPersonalUISettingsPage Which;

		FConfigScene(FAutomationTestBase& InTest, const FString& Name, EPersonalUISettingsPage InPage = EPersonalUISettingsPage::GamePlay)
			: Test(InTest)
			, Which(InPage)
			, PreviousIni(GGameUserSettingsIni)
		{
			FConfigFile File;
			File.NoSave = true;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / (Name + TEXT(".ini"));
			GConfig->SetFile(GGameUserSettingsIni, &File);
			FPersonalUIStyle::SetDataDirForTests(FString());
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation") / (Name + TEXT(".windows.json")));
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::Save(100);
			PersonalUIScale::ResetForTests();
			PersonalUIScale::Update(1200);
			FSlateApplication& Slate = FSlateApplication::Get();
			const TSharedRef<SViewport> Viewport = SNew(SViewport).ViewportInterface(Game)
				[
					SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]
				];
			Window = SNew(SWindow).ClientSize(FVector2D(Size))[Viewport];
			PreviousViewport = Slate.GetGameViewport();
			PreviousFocus = Slate.GetUserFocusedWidget(0);
			Slate.AddWindow(Window.ToSharedRef(), false);
			Slate.RegisterGameViewport(Viewport);
			Frame();
			const int32 Section = PersonalUIMenu::FindSection(TEXT("Settings"));
			Id = PersonalUIMenu::OpenNew(Section, PersonalUIMenu::FindPage(Section, *PersonalUISettings::PageName(Which)), FString(), TEXT("test"));
			PersonalUIWindows::Desk().MoveTo(Id, FIntPoint(50, 50));
			Frame();
			Frame();
		}

		~FConfigScene()
		{
			FSlateApplication& Slate = FSlateApplication::Get();
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			Slate.UnregisterGameViewport();
			if (PreviousViewport)
			{
				Slate.RegisterGameViewport(PreviousViewport.ToSharedRef());
			}
			Slate.RequestDestroyWindow(Window.ToSharedRef());
			if (PreviousFocus)
			{
				Slate.SetUserFocus(0, PreviousFocus);
			}
			PersonalUIWindows::SetSavePathForTests(FString());
			GGameUserSettingsIni = PreviousIni;
			PersonalUIScale::ResetForTests();
			PersonalUIScale::SetTestStep(0);
		}

		/** A frame as the game's: the scale's change (the subsystem's tick), then Slate's layout, ticks and paint. */
		void Frame()
		{
			++GFrameCounter;
			PersonalUIScale::Update(1200);
			if (!bDeskLate)
			{
				PersonalUIWindows::Desk().SetScreen(Size, PersonalUIScale::Step());
			}
			Window->SlatePrepass(1.f);
			const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(Size), FSlateLayoutTransform());
			Grid.SetHittestArea(FVector2D::ZeroVector, FVector2D(Size));
			Grid.Clear();
			FSlateWindowElementList Elements(Window);
			const FPaintArgs Args(nullptr, Grid, FVector2D::ZeroVector, FApp::GetCurrentTime(), 0.f);
			Window->Paint(Args, Geometry, Geometry.GetLayoutBoundingRect(), Elements, 0, FWidgetStyle(), true);
		}

		TSharedPtr<SPersonalUISettingsPage> Page() const
		{
			for (const TSharedRef<SPersonalUISettingsPage>& P : PersonalUISettings::Pages())
			{
				if (P->GetWindowId() == Id && P->GetPage() == Which)
				{
					return P;
				}
			}
			return nullptr;
		}

		TSharedPtr<SPersonalUISlider> Slider() const
		{
			const TSharedPtr<SPersonalUISettingsPage> P = Page();
			return P ? P->GetSlider(TEXT("Interface Scale")) : nullptr;
		}

		void Key(FKey K)
		{
			FSlateApplication& Slate = FSlateApplication::Get();
			Slate.ProcessKeyDownEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0));
			Slate.ProcessKeyUpEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0));
		}

		/** A click on a control at a pixel of it across, its replies carried out as Slate does. */
		void Click(const TSharedRef<SWidget>& S, int32 AtPx)
		{
			FSlateApplication& Slate = FSlateApplication::Get();
			const FGeometry G = S->GetCachedGeometry();
			const FVector2D At = FVector2D(G.LocalToAbsolute(FVector2f((AtPx + .5f) / G.Scale, G.GetLocalSize().Y / 2.f)));
			const FPointerEvent Down(0, At, At, TSet<FKey>({EKeys::LeftMouseButton}), EKeys::LeftMouseButton, 0.f, FModifierKeysState());
			const FPointerEvent Up(0, At, At, TSet<FKey>(), EKeys::LeftMouseButton, 0.f, FModifierKeysState());
			FWidgetPath Path;
			if (!Test.TestTrue(TEXT("the control is in the window"), Slate.FindPathToWidget(S, Path)))
			{
				return;
			}
			PersonalUIControls::HandlePressAt(At);
			Slate.ProcessExternalReply(Path, S->OnMouseButtonDown(G, Down));
			Slate.ProcessExternalReply(Path, S->OnMouseButtonUp(G, Up));
		}

		/** A row of the page from the top of the view, in pixels (the slider: its label and its track). */
		FIntRect InView(const FString& From, const FString& To) const
		{
			const TSharedPtr<SPersonalUISettingsPage> P = Page();
			const FIntRect* A = P ? P->GetPlaced().Find(TEXT("content:") + From) : nullptr;
			const FIntRect* B = P ? P->GetPlaced().Find(TEXT("content:") + To) : nullptr;
			const int32 Offset = P && P->GetScrollBox() ? FMath::RoundToInt(P->GetScrollBox()->GetOffsetPx()) : 0;
			return A && B ? FIntRect(A->Min.X, A->Min.Y - Offset, B->Max.X, B->Max.Y - Offset) : FIntRect();
		}

		FIntRect SliderInView() const { return InView(TEXT("slider label Interface Scale"), TEXT("slider track Interface Scale")); }

	private:
		const FString PreviousIni;
		TSharedPtr<SWindow> Window;
		TSharedPtr<SViewport> PreviousViewport;
		TSharedPtr<SWidget> PreviousFocus;
		FHittestGrid Grid;
	};
}

// The rules: which made step each kind is drawn from at every step, and the sizes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIScaleRulesTest, "ACE.Personal.UI.Scale.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIScaleRulesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIScaleTests;
	FPersonalUIStyle::SetDataDirForTests(FString());
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	TestTrue(TEXT("made steps 80, 100, 120"), PersonalUISizes::IsMadeStep(80) && PersonalUISizes::IsMadeStep(100) && PersonalUISizes::IsMadeStep(120) && !PersonalUISizes::IsMadeStep(90));
	TestTrue(TEXT("baked sets 80 to 160 (140 and 160 for the Shortcut Menu)"), PersonalUISizes::IsTextureSet(140) && PersonalUISizes::IsTextureSet(160) && !PersonalUISizes::IsTextureSet(110));
	// The nine-slice borders.
	const TPair<int32, int32> Matching[] = {{80, 80}, {87, 80}, {88, 100}, {100, 100}, {112, 100}, {113, 120}, {120, 120}};
	for (const TPair<int32, int32>& M : Matching)
	{
		TestEqual(FString::Printf(TEXT("nine-slices at %d%% from %d"), M.Key, M.Value), PersonalUISizes::MatchingMadeStep(M.Key), M.Value);
		TestEqual(FString::Printf(TEXT("frame_thin at %d%%: set %d"), M.Key, M.Value), Style.SetAt(TEXT("frame_thin"), M.Key), M.Value);
	}
	// The thin frame's band follows the size table at the borders.
	for (int32 Step = 80; Step <= 120; ++Step)
	{
		const int32 Band = PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step);
		const int32 Set = PersonalUISizes::MatchingMadeStep(Step);
		TestEqual(FString::Printf(TEXT("%d%%: the 4 px frame's band (%d) is its set's (%d%%)"), Step, Band, Set), Band, PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Set));
	}
	// Art and controls: the source, the size, at every step from 81 to 119.
	const TArray<FName> Art = ResampledPieces();
	TestTrue(FString::Printf(TEXT("the manifest has the art and control pictures (%d)"), Art.Num()), Art.Num() > 300);
	int32 Wrong = 0;
	for (int32 Step = 81; Step <= 119; ++Step)
	{
		const int32 Source = PersonalUISizes::ResampleSourceStep(Step);
		if (Step == 100)
		{
			TestEqual(TEXT("100 is its own"), Source, 100);
			continue;
		}
		TestEqual(FString::Printf(TEXT("%d%%: resampled from %d"), Step, Step < 100 ? 100 : 120), Source, Step < 100 ? 100 : 120);
		for (const FName& Name : Art)
		{
			const FPersonalUIStyle::FPiece* Piece = Style.FindPiece(Name);
			const FPersonalUIStyle::FStepInfo* Info = Piece ? Piece->Steps.Find(100) : nullptr;
			if (!Info)
			{
				++Wrong;
				continue;
			}
			// Its own box at the layout's size, round(px * step / 100), and the step's pad around it (Interface Scale fixes: the layout's size wins).
			const int32 Pad100 = FMath::RoundToInt(Piece->PadCss), Pad = FMath::RoundToInt(Piece->PadCss * Step / 100.f);
			const FIntPoint Want(int32(FMath::RoundHalfToEven(double(Info->Size.X - 2 * Pad100) * Step / 100.0)) + 2 * Pad,
				int32(FMath::RoundHalfToEven(double(Info->Size.Y - 2 * Pad100) * Step / 100.0)) + 2 * Pad);
			if (Style.SetAt(Name, Step) != 0 || Style.ManifestSizeAt(Name, Step) != Want)
			{
				++Wrong;
				AddError(FString::Printf(TEXT("%d%%: %s is %dx%d from set %d, want %dx%d resampled"), Step, *Name.ToString(), Style.ManifestSizeAt(Name, Step).X,
					Style.ManifestSizeAt(Name, Step).Y, Style.SetAt(Name, Step), Want.X, Want.Y));
			}
		}
	}
	TestEqual(TEXT("every art and control picture at every step: its size, resampled"), Wrong, 0);
	TestEqual(TEXT("heading_line, a flat line, comes from the matching made step"), Style.SetAt(TEXT("heading_line"), 93), 100);
	TestEqual(TEXT("a tile from the matching made step"), Style.SetAt(TEXT("tile_stone"), 113), 120);
	// PersonalUIFrame measures the texture drawn: between the made steps, the matching set's bake.
	const int32 H = 400;
	TestEqual(TEXT("FrameInnerTop at 87% is the 80% bake's"), PersonalUIFrame::FrameInnerTop(TEXT("frame_thin"), 87, H), PersonalUIFrame::FrameInnerTop(TEXT("frame_thin"), 80, H));
	TestEqual(TEXT("FrameInnerTop at 112% is the 100% bake's"), PersonalUIFrame::FrameInnerTop(TEXT("frame_thin"), 112, H), PersonalUIFrame::FrameInnerTop(TEXT("frame_thin"), 100, H));
	TestEqual(TEXT("FrameInnerTop at 113% is the 120% bake's"), PersonalUIFrame::FrameInnerTop(TEXT("frame_thin"), 113, H), PersonalUIFrame::FrameInnerTop(TEXT("frame_thin"), 120, H));
	TestTrue(TEXT("FrameInnerTop at 93% is read"), PersonalUIFrame::FrameInnerTop(TEXT("frame_thin"), 93, H) > 0.f);
	return true;
}

// The textures drawn at steps between the made steps: the resampled pictures at their sizes, the nine-slices from the matching set.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIScaleTexturesTest, "ACE.Personal.UI.Scale.Textures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIScaleTexturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIScaleTests;
	FStepScope Scope;
	FPersonalUIStyle::SetDataDirForTests(FString());
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	Style.ResetErrors();
	const TArray<FName> Art = ResampledPieces();
	// A sample of steps on both sides of 100 and at the nine-slice borders (every step is checked by its sizes in Scale.Rules).
	for (const int32 Step : {81, 87, 88, 90, 93, 99, 101, 107, 110, 112, 113, 117, 119})
	{
		PersonalUIScale::SetTestStep(Step);
		int32 Wrong = 0;
		for (const FName& Name : Art)
		{
			const FIntPoint Drawn = Style.SizePx(Name);
			if (Drawn != Style.ManifestSizeAt(Name, Step) || Style.IsFallback(Name))
			{
				++Wrong;
				AddError(FString::Printf(TEXT("%d%%: %s drawn %dx%d, want %dx%d"), Step, *Name.ToString(), Drawn.X, Drawn.Y, Style.ManifestSizeAt(Name, Step).X, Style.ManifestSizeAt(Name, Step).Y));
			}
		}
		TestEqual(FString::Printf(TEXT("%d%%: %d art and control pictures drawn at their resampled size"), Step, Art.Num()), Wrong, 0);
		const FPersonalUIStyle::FStepChange& Change = Style.LastStepChange();
		AddInfo(FString::Printf(TEXT("%d%%: %d resampled from %d in %.1f ms (read and resample %.1f, textures %.1f), change %.1f ms"), Step, Change.Resampled, Change.Source,
			Change.ResampleMs + Change.UploadMs, Change.ResampleMs, Change.UploadMs, Change.TotalMs));
		// The nine-slices: the matching set's texture, its margins.
		const int32 Set = PersonalUISizes::MatchingMadeStep(Step);
		for (const TCHAR* Piece : {TEXT("frame_thin"), TEXT("button_red"), TEXT("tab_line"), TEXT("tile_stone")})
		{
			const FPersonalUIStyle::FPiece* Info = Style.FindPiece(Piece);
			const FPersonalUIStyle::FStepInfo* AtSet = Info ? Info->Steps.Find(Set) : nullptr;
			if (TestNotNull(FString::Printf(TEXT("%s in the manifest at %d"), Piece, Set), AtSet))
			{
				TestEqual(FString::Printf(TEXT("%d%%: %s drawn from %d%% (%dx%d)"), Step, Piece, Set, AtSet->Size.X, AtSet->Size.Y), Style.SizePx(Piece), AtSet->Size);
			}
		}
		const FPersonalUIStyle::FPiece* Frame = Style.FindPiece(TEXT("frame_thin"));
		const FSlateBrush* Brush = Style.GetBrush(TEXT("frame_thin"));
		if (Frame && Frame->Steps.Contains(Set) && Brush)
		{
			const float Want = Frame->Steps[Set].MarginsPx.Left / float(Frame->Steps[Set].Size.X);
			TestTrue(FString::Printf(TEXT("%d%%: frame_thin's margins are its set's"), Step), FMath::IsNearlyEqual(Brush->Margin.Left, Want, 1e-4f));
		}
		TestEqual(FString::Printf(TEXT("%d%%: the pad drawn around frame_thin is its set's"), Step), Style.PadPx(TEXT("frame_thin")), FMath::RoundToInt(8.f * Set / 100.f));
	}
	// At the made steps, every piece is the step's own.
	for (const int32 Step : {80, 100, 120})
	{
		PersonalUIScale::SetTestStep(Step);
		for (const TCHAR* Piece : {TEXT("gem_on"), TEXT("check_on"), TEXT("frame_thin")})
		{
			const FPersonalUIStyle::FPiece* Info = Style.FindPiece(Piece);
			if (Info && Info->Steps.Contains(Step))
			{
				TestEqual(FString::Printf(TEXT("%d%%: %s is the bake"), Step, Piece), Style.SizePx(Piece), Info->Steps[Step].Size);
			}
		}
		TestEqual(FString::Printf(TEXT("%d%%: nothing resampled"), Step), Style.LastStepChange().Resampled, 0);
	}
	TestEqual(TEXT("no texture errors"), Style.Errors().Num(), 0);
	for (const FString& E : Style.Errors())
	{
		AddError(E);
	}
	return true;
}

// The resample itself: sizes, a flat picture stays flat, clear stays clear, premultiplied edges keep their color.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIScaleResampleTest, "ACE.Personal.UI.Scale.Resample",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIScaleResampleTest::RunTest(const FString& Parameters)
{
	const int32 W = 48, H = 30;
	TArray<uint8> Src;
	Src.SetNumZeroed(W * H * 4);
	// The left half a flat orange, opaque; the right half clear (with junk color, which must not bleed in).
	for (int32 Y = 0; Y < H; ++Y)
	{
		for (int32 X = 0; X < W; ++X)
		{
			uint8* P = &Src[(Y * W + X) * 4];
			if (X < W / 2)
			{
				P[0] = 40; P[1] = 120; P[2] = 220; P[3] = 255;
			}
			else
			{
				P[0] = 255; P[1] = 0; P[2] = 255; P[3] = 0;
			}
		}
	}
	TArray<uint8> Out;
	TestTrue(TEXT("resampled"), PersonalUIResample::Lanczos(Src.GetData(), W, H, 44, 28, Out));
	TestEqual(TEXT("its size"), Out.Num(), 44 * 28 * 4);
	bool bFlat = true, bClear = true, bNoBleed = true;
	for (int32 Y = 0; Y < 28; ++Y)
	{
		for (int32 X = 0; X < 44; ++X)
		{
			const uint8* P = &Out[(Y * 44 + X) * 4];
			if (X < 18)
			{
				bFlat &= FMath::Abs(P[0] - 40) <= 1 && FMath::Abs(P[1] - 120) <= 1 && FMath::Abs(P[2] - 220) <= 1 && P[3] >= 254;
			}
			else if (X > 26)
			{
				bClear &= P[3] <= 1;
			}
			else if (P[3] > 8)
			{
				// At the edge: partly covered, the color is the orange's (premultiplied), never the clear side's magenta.
				bNoBleed &= FMath::Abs(P[0] - 40) <= 12 && FMath::Abs(P[1] - 120) <= 12 && FMath::Abs(P[2] - 220) <= 12;
			}
		}
	}
	TestTrue(TEXT("a flat area stays flat"), bFlat);
	TestTrue(TEXT("a clear area stays clear"), bClear);
	TestTrue(TEXT("no color from clear pixels at the edge (premultiplied alpha)"), bNoBleed);
	TestFalse(TEXT("a size of 0 is refused"), PersonalUIResample::Lanczos(Src.GetData(), W, H, 0, 10, Out));
	return true;
}

// The new 4 px frame: the client's three textures are the files given (Mockups\Frame_New_Textures) and the theme's copies.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIScaleFrameFilesTest, "ACE.Personal.UI.Scale.FrameFiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIScaleFrameFilesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIScaleTests;
	FPersonalUIStyle::SetDataDirForTests(FString());
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	const FString Theme = ThemeDir();
	const FString Given = Theme.IsEmpty() ? FString() : FPaths::Combine(Theme, TEXT(".."), TEXT("Mockups"), TEXT("Frame_New_Textures"));
	if (Theme.IsEmpty())
	{
		AddInfo(TEXT("The theme (-PersonalUITheme=) is not given: the client's textures are checked by size only."));
	}
	const int32 Sizes[] = {179, 224, 269};
	const int32 Steps[] = {80, 100, 120};
	for (int32 I = 0; I < 3; ++I)
	{
		const int32 Step = Steps[I];
		TArray<uint8> Client, File, Copy;
		const FString ClientPath = FPersonalUIStyle::DataDir() / FString::Printf(TEXT("Textures/%d/frame_thin.png"), Step);
		TestTrue(FString::Printf(TEXT("%d: the client's frame_thin"), Step), FFileHelper::LoadFileToArray(Client, *ClientPath));
		const FPersonalUIStyle::FPiece* Piece = Style.FindPiece(TEXT("frame_thin"));
		if (TestNotNull(TEXT("frame_thin in the manifest"), Piece) && Piece->Steps.Contains(Step))
		{
			TestEqual(FString::Printf(TEXT("%d: the manifest's size is unchanged"), Step), Piece->Steps[Step].Size, FIntPoint(Sizes[I], Sizes[I]));
		}
		if (!Given.IsEmpty() && FFileHelper::LoadFileToArray(File, *(Given / FString::Printf(TEXT("%d/frame_thin.png"), Step))))
		{
			TestTrue(FString::Printf(TEXT("%d: the client's file is the one given, byte for byte"), Step), Client == File);
			if (FFileHelper::LoadFileToArray(Copy, *(Theme / FString::Printf(TEXT("Textures/%d/frame_thin.png"), Step))))
			{
				TestTrue(FString::Printf(TEXT("%d: the theme's copy is the one given"), Step), Copy == File);
			}
			TestTrue(FString::Printf(TEXT("%d: the old one is kept in Textures/Replaced"), Step),
				IFileManager::Get().FileExists(*(Theme / FString::Printf(TEXT("Textures/Replaced/%d/frame_thin.png"), Step))));
		}
		else if (!Given.IsEmpty())
		{
			AddInfo(FString::Printf(TEXT("%d: the file given is not on this computer"), Step));
		}
	}
	return true;
}

// Interface Scale fixes: the arrow keys on Config's Interface Scale slider, through Slate's own key routing in a real window: every press applies,
// also though each change of the scale builds the window and its page again; a press somewhere else ends it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIScaleSliderKeysTest, "ACE.Personal.UI.Scale.SliderKeys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIScaleSliderKeysTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIScaleTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FConfigScene Scene(*this, TEXT("PersonalUIScaleSliderKeys"));
	auto Frame = [&Scene] { Scene.Frame(); };
	auto Slider = [&Scene] { return Scene.Slider(); };
	auto Key = [&Scene](FKey K) { Scene.Key(K); };
	auto Click = [&Scene](const TSharedRef<SPersonalUISlider>& S, int32 AtPx) { Scene.Click(S, AtPx); };
	if (!TestTrue(TEXT("the Interface Scale slider on Game Play"), Slider().IsValid()))
	{
		return true;
	}
	TestEqual(TEXT("it starts at 100%"), PersonalUIScale::Step(), 100);
	Click(Slider().ToSharedRef(), Slider()->HandleLeftPx(100.f) + 8);
	TestTrue(TEXT("a click gives it the keyboard focus"), Slider()->HasKeyboardFocus());
	const TWeakPtr<SPersonalUISlider> First = Slider();
	for (int32 I = 1; I <= 5; ++I)
	{
		Key(EKeys::Right);
		Frame();
		TestEqual(FString::Printf(TEXT("Right %d: the scale in effect"), I), PersonalUIScale::Step(), 100 + I);
		const TSharedPtr<SPersonalUISlider> S = Slider();
		if (TestTrue(FString::Printf(TEXT("Right %d: the slider"), I), S.IsValid()))
		{
			TestEqual(FString::Printf(TEXT("Right %d: the slider's value"), I), S->GetValue(), 100.f + I);
			TestTrue(FString::Printf(TEXT("Right %d: it keeps the focus"), I), S->HasKeyboardFocus());
		}
	}
	TestEqual(TEXT("Right five times from 100: 105"), PersonalUIScale::SavedStep(), 105);
	TestTrue(TEXT("the page was built again on the way"), Slider() != First.Pin());
	for (const FKey& K : {EKeys::Left, EKeys::Down, EKeys::Down, EKeys::Up})
	{
		Key(K);
		Frame();
	}
	TestEqual(TEXT("Left, Down, Down, Up: 103"), PersonalUIScale::Step(), 103);
	// Two presses in one frame.
	Key(EKeys::Left);
	Key(EKeys::Left);
	Frame();
	TestEqual(TEXT("two presses in one frame: 101"), PersonalUIScale::Step(), 101);
	// A click on the track changes the scale itself; the keys go on from there.
	Click(Slider().ToSharedRef(), Slider()->HandleLeftPx(90.f) + 8);
	Frame();
	const int32 Clicked = PersonalUIScale::Step();
	TestTrue(FString::Printf(TEXT("a click on the track at 90%%: %d%%"), Clicked), FMath::Abs(Clicked - 90) <= 1);
	Key(EKeys::Right);
	Frame();
	Key(EKeys::Right);
	Frame();
	TestEqual(TEXT("two presses after it"), PersonalUIScale::Step(), Clicked + 2);
	// A press somewhere else: the keys are the game's again.
	PersonalUIControls::HandlePressAt(FVector2D(5.0, 5.0));
	TestFalse(TEXT("a press somewhere else takes the focus"), Slider()->HasKeyboardFocus());
	const int32 Keys = Scene.Game->Keys;
	Key(EKeys::Right);
	Frame();
	TestEqual(TEXT("no change after it"), PersonalUIScale::Step(), Clicked + 2);
	TestEqual(TEXT("the key went to the game"), Scene.Game->Keys, Keys + 1);
	return true;
}

// Settings scroll (gvbz, 2026-12-11): Game Play and Config show the same part after a change of any setting. The scale builds the window
// and the page again: the row in view stays at its place (in css px), the control used last stays in view.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIScaleConfigScrollTest, "ACE.Personal.UI.Scale.ConfigScroll",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIScaleConfigScrollTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIScaleTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	PersonalUISettingsConfig::FEnv Env;
	Env.SetEngine = [](const FString&, float, const FString&) {};
	Env.SendOption = [](int32, bool) {};
	Env.ResetRetail = [] {};
	Env.LegionsCache = [](bool& E, bool& C, bool& T, bool& G, bool& B) { E = C = T = G = B = true; return true; };
	PersonalUISettingsConfig::ResetForTests();
	PersonalUISettingsConfig::SetEnvForTests(&Env);
	ON_SCOPE_EXIT
	{
		PersonalUISettingsConfig::SetEnvForTests(nullptr);
		PersonalUISettingsConfig::ResetForTests();
	};
	{
	FConfigScene Scene(*this, TEXT("PersonalUIScaleConfigScroll"));
	Scene.bDeskLate = true;
	Scene.Frame();
	auto Box = [&Scene] { return Scene.Page()->GetScrollBox(); };
	auto Frames = [&Scene](int32 N) { for (int32 I = 0; I < N; ++I) { Scene.Frame(); } };
	auto Css = [](int32 Px) { return Px * 100.f / PersonalUIScale::Step(); };
	// The slider in view, and no further than Within css px from a place.
	auto SliderAt = [&](const FString& What, float TopCss, float Within)
	{
		const FIntRect R = Scene.SliderInView();
		TestTrue(What + FString::Printf(TEXT(": the slider in view (%d to %d of %d)"), R.Min.Y, R.Max.Y, Box()->ViewPx()), R.Height() > 0 && R.Min.Y >= 0 && R.Max.Y <= Box()->ViewPx());
		TestTrue(What + FString::Printf(TEXT(": at its place (%.1f, before %.1f css px)"), Css(R.Min.Y), TopCss), FMath::Abs(Css(R.Min.Y) - TopCss) <= Within);
	};
	if (!TestTrue(TEXT("Game Play with its scroll box"), Scene.Page() && Box() && Box()->IsNeeded() && Scene.Slider()))
	{
		return true;
	}
	// 1. The slider in the view (on Game Play it is near the content's top, under the client's three rows of the group): 100 to 110,
	// 110 to 90, every frame of it.
	auto ScrollSliderTo = [&](float Share)
	{
		const FIntRect R = Scene.SliderInView();
		Box()->SetOffsetPx(Box()->GetOffsetPx() + R.Min.Y - FMath::RoundToInt(Box()->ViewPx() * Share));
		Frames(1);
	};
	ScrollSliderTo(.1f);
	const FIntRect Start = Scene.SliderInView();
	const float StartOffset = Box()->GetOffsetPx();
	TestTrue(FString::Printf(TEXT("the slider starts in view, scrolled (%d of %d, offset %.0f)"), Start.Min.Y, Box()->ViewPx(), StartOffset),
		Start.Min.Y > 0 && Start.Max.Y <= Box()->ViewPx() && StartOffset > 0.f);
	for (const int32 Step : {110, 90, 100})
	{
		PersonalUIScale::Save(Step);
		for (int32 F = 1; F <= 8; ++F)
		{
			Scene.Frame();
			SliderAt(FString::Printf(TEXT("%d%%, frame %d"), Step, F), float(Start.Min.Y), 2.f);
		}
		const int32 Row = PersonalUISizes::CssPx(47.f, Step);
		TestTrue(FString::Printf(TEXT("%d%%: within one row of its place, in pixels"), Step), FMath::Abs(Scene.SliderInView().Min.Y - Start.Min.Y) <= Row);
	}
	TestEqual(TEXT("back at 100%: the same scroll position"), Box()->GetOffsetPx(), StartOffset);

	// 2. By keys, the slider on the view's top line: in view after every press, and no rounding that adds up.
	Box()->SetOffsetPx(Box()->GetOffsetPx() + Scene.SliderInView().Min.Y);
	Frames(2);
	const float KeyTop = float(Scene.SliderInView().Min.Y), KeyOffset = Box()->GetOffsetPx();
	TestEqual(TEXT("the slider on the view's top line"), Scene.SliderInView().Min.Y, 0);
	Scene.Click(Scene.Slider().ToSharedRef(), Scene.Slider()->HandleLeftPx(100.f) + 8);
	for (int32 I = 1; I <= 5; ++I)
	{
		Scene.Key(EKeys::Right);
		Scene.Frame();
		TestEqual(FString::Printf(TEXT("Right %d: the scale"), I), PersonalUIScale::Step(), 100 + I);
		SliderAt(FString::Printf(TEXT("Right %d"), I), KeyTop, 2.f);
	}
	TestTrue(TEXT("the slider keeps the keyboard focus"), Scene.Slider()->HasKeyboardFocus());
	for (int32 I = 0; I < 5; ++I)
	{
		Scene.Key(EKeys::Left);
		Scene.Frame();
	}
	Frames(6);
	TestEqual(TEXT("five presses back: the same scroll position"), Box()->GetOffsetPx(), KeyOffset);

	// 4. A check box near the bottom: the same scroll position.
	Box()->SetOffsetPx(Box()->MaxOffsetPx());
	Frames(2);
	const float End = Box()->GetOffsetPx();
	TestTrue(TEXT("scrolled to the end"), End > 0.f);
	for (const TCHAR* Label : {TEXT("Cooldown Timers"), TEXT("Cooldown Timers")})
	{
		const TSharedPtr<SPersonalUICheck> Check = Scene.Page()->GetCheck(Label);
		if (TestTrue(TEXT("the check box near the bottom"), Check.IsValid()))
		{
			const bool bWas = Check->IsChecked();
			Scene.Click(Check.ToSharedRef(), 8);
			Frames(4);
			TestTrue(TEXT("it changed"), Scene.Page()->GetCheck(Label)->IsChecked() != bWas);
			TestEqual(TEXT("a check box: the same scroll position"), Box()->GetOffsetPx(), End);
		}
	}
	// 5. From the end, every scale stays within the content.
	for (const int32 Step : {80, 120, 100})
	{
		PersonalUIScale::Save(Step);
		Frames(8);
		TestTrue(FString::Printf(TEXT("%d%%: still at the end (%.0f of %.0f)"), Step, Box()->GetOffsetPx(), Box()->MaxOffsetPx()),
			Box()->GetOffsetPx() <= Box()->MaxOffsetPx() && Box()->GetOffsetPx() >= Box()->MaxOffsetPx() - 3.f);
	}

	}
	{
	// 3. Config in a window as tall as the screen: at a larger scale its view holds less, and the check box used last, at its bottom,
	// stays in view.
	FConfigScene Scene(*this, TEXT("PersonalUIScaleConfigScroll2"), EPersonalUISettingsPage::Config);
	Scene.bDeskLate = true;
	Scene.Frame();
	auto Box = [&Scene] { return Scene.Page()->GetScrollBox(); };
	auto Frames = [&Scene](int32 N) { for (int32 I = 0; I < N; ++I) { Scene.Frame(); } };
	auto Css = [](int32 Px) { return Px * 100.f / PersonalUIScale::Step(); };
	const FString Used = TEXT("check Use Mouse Turning");
	if (!TestTrue(TEXT("Config with its scroll box and Use Mouse Turning"), Scene.Page() && Box() && Scene.Page()->GetCheck(TEXT("Use Mouse Turning"))))
	{
		return true;
	}
	{
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		FPersonalUIWindowSaved Tall;
		Tall.InsideCss = FVector2D(PersonalUIMenu::InsideWidthCss, 2000.0);
		Tall.bHasSize = true;
		// Config's height is kept under the page's own id.
		Desk.SetSaved(PersonalUIMenu::ConfigPageId, &Tall);
		Frames(3);
		const float TallView = Css(Box()->ViewPx());
		Box()->SetOffsetPx(Box()->GetOffsetPx() + Scene.InView(Used, Used).Max.Y - Box()->ViewPx());
		Frames(1);
		// The box sends the option through the test env (nothing changes): the row is the one used last.
		Scene.Click(Scene.Page()->GetCheck(TEXT("Use Mouse Turning")).ToSharedRef(), 8);
		PersonalUIScale::Save(110);
		Frames(8);
		TestTrue(FString::Printf(TEXT("a tall window: the view holds less (%.0f, before %.0f css px)"), Css(Box()->ViewPx()), TallView), Css(Box()->ViewPx()) < TallView - 20.f);
		const FIntRect R = Scene.InView(Used, Used);
		TestTrue(FString::Printf(TEXT("a tall window: the row used last in view (%d to %d of %d)"), R.Min.Y, R.Max.Y, Box()->ViewPx()), R.Min.Y >= 0 && R.Max.Y <= Box()->ViewPx());
		Desk.SetSaved(PersonalUIMenu::ConfigPageId, nullptr);
		PersonalUIScale::Save(100);
		Frames(8);
	}
	// 6. An AC2 artwork row: the import's status line comes above it, and the row stays where it was clicked.
	const PersonalUISettingsConfig::FRow* Artwork = PersonalUISettingsConfig::FindRow(TEXT("LegionsTrees"));
	if (TestTrue(TEXT("the AC2 trees row"), Artwork && Scene.Page()->GetCheck(Artwork->Label)))
	{
		const FString Name = TEXT("check ") + Artwork->Label;
		Box()->SetOffsetPx(Box()->GetOffsetPx() + Scene.InView(Name, Name).Min.Y - Box()->ViewPx() / 2);
		Frames(2);
		const FIntRect Before = Scene.InView(Name, Name);
		const FString Status = Scene.Page()->GetConfigStatusText();
		const int32 Built = Scene.Page()->GetBuildCount();
		Scene.Click(Scene.Page()->GetCheck(Artwork->Label).ToSharedRef(), 8);
		Frames(8);
		TestTrue(TEXT("the status line changed and the page was built again"), Scene.Page()->GetConfigStatusText() != Status && Scene.Page()->GetBuildCount() > Built);
		TestEqual(TEXT("the AC2 row stays at its place"), Scene.InView(Name, Name).Min.Y, Before.Min.Y);
	}
	}
	return true;
}

// Settings scroll (gvbz, 2026-12-11): Character and Keybinds keep their place too, Keybinds also its group and its selected row. The scale
// builds the window and the page again; a key file loaded and Defaults build nothing; another group and Set Key... replace the rows.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIScaleSettingsScrollTest, "ACE.Personal.UI.Scale.SettingsScroll",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIScaleSettingsScrollTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIScaleTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	uint32 O1 = ACECharacterOptions::Options1Default, O2 = ACECharacterOptions::Options2Default;
	PersonalUISettings::FEnv Env;
	Env.Options1 = [&O1] { return O1; };
	Env.Options2 = [&O2] { return O2; };
	Env.SendOption = [&O1, &O2](int32 Option, bool bOn)
	{
		const FACECharacterOptionDesc* D = ACECharacterOptions::Find(Option);
		uint32& W = D->bInOptions2 ? O2 : O1;
		W = bOn ? (W | D->Flag) : (W & ~D->Flag);
	};
	PersonalUISettings::SetEnvForTests(&Env);
	TArray<FString> Notices;
	PersonalUIKeybinds::FEnv KeysEnv;
	KeysEnv.Folder = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIScaleSettingsScroll");
	KeysEnv.Notices = &Notices;
	PersonalUIKeybinds::SetEnvForTests(&KeysEnv);
	PersonalUIKeybinds::ResetForTests();
	const FKey SelectedBefore = PersonalUIKeybinds::SelectedCommand();
	ON_SCOPE_EXIT
	{
		PersonalUISettings::SetEnvForTests(nullptr);
		PersonalUIKeybinds::ResetForTests();
		PersonalUIKeybinds::SetEnvForTests(nullptr);
		PersonalUIKeybinds::SelectCommand(SelectedBefore);
		// The scene's settings file is gone: the keys in effect are the computer's again.
		ACEInputBindings::Reload();
	};
	auto Css = [](int32 Px) { return Px * 100.f / PersonalUIScale::Step(); };

	// A row in the lower half of the view stays in view at its place through 100, 110, 90, 100, on every frame; back at 100% the same position.
	auto KeepsRow = [&](FConfigScene& Scene, const FString& What, const FString& Row, TFunction<void(const FString&)> Also)
	{
		const FIntRect Start = Scene.InView(Row, Row);
		const int32 View = Scene.Page()->GetScrollBox()->ViewPx();
		const float StartOffset = Scene.Page()->GetScrollBox()->GetOffsetPx();
		TestTrue(What + FString::Printf(TEXT(": %s starts in the lower half (%d of %d, scrolled %.0f)"), *Row, Start.Min.Y, View, StartOffset),
			Start.Height() > 0 && Start.Min.Y >= View / 2 && Start.Max.Y <= View && StartOffset > 0.f);
		for (const int32 Step : {110, 90, 100})
		{
			const TWeakPtr<SPersonalUISettingsPage> Before = Scene.Page();
			PersonalUIScale::Save(Step);
			for (int32 F = 1; F <= 8; ++F)
			{
				Scene.Frame();
				const FString At = What + FString::Printf(TEXT(", %d%%, frame %d"), Step, F);
				const FIntRect R = Scene.InView(Row, Row);
				const int32 Now = Scene.Page()->GetScrollBox()->ViewPx();
				TestTrue(At + FString::Printf(TEXT(": the row in view (%d to %d of %d)"), R.Min.Y, R.Max.Y, Now), R.Height() > 0 && R.Min.Y >= 0 && R.Max.Y <= Now);
				TestTrue(At + FString::Printf(TEXT(": at its place (%.1f, before %d css px)"), Css(R.Min.Y), Start.Min.Y), FMath::Abs(Css(R.Min.Y) - Start.Min.Y) <= 2.f);
				if (Also)
				{
					Also(At);
				}
			}
			TestTrue(What + FString::Printf(TEXT(", %d%%: the page is a new one"), Step), Scene.Page() != Before.Pin());
		}
		TestEqual(What + TEXT(": back at 100%, the same scroll position"), Scene.Page()->GetScrollBox()->GetOffsetPx(), StartOffset);
	};
	auto Frames = [](FConfigScene& Scene, int32 N) { for (int32 I = 0; I < N; ++I) { Scene.Frame(); } };
	auto ScrollRowTo = [&](FConfigScene& Scene, const FString& Row, float Share)
	{
		const TSharedPtr<SPersonalUIScrollBox> Box = Scene.Page()->GetScrollBox();
		Box->SetOffsetPx(Box->GetOffsetPx() + Scene.InView(Row, Row).Min.Y - FMath::RoundToInt(Box->ViewPx() * Share));
		Frames(Scene, 2);
	};

	// 1. Character.
	{
		FConfigScene Scene(*this, TEXT("PersonalUIScaleCharacterScroll"), EPersonalUISettingsPage::Character);
		Scene.bDeskLate = true;
		Scene.Frame();
		if (!TestTrue(TEXT("Character with its scroll box"), Scene.Page() && Scene.Page()->GetScrollBox() && Scene.Page()->GetScrollBox()->IsNeeded()))
		{
			return true;
		}
		TestEqual(TEXT("Character opens at the top"), Scene.Page()->GetScrollBox()->GetOffsetPx(), 0.f);
		// The option nearest to 500 css px down the content.
		FString Label;
		int32 Best = MAX_int32;
		for (const FString& Key : Scene.Page()->GetCheckKeys())
		{
			const FString Name = TEXT("check ") + Key;
			if (const int32 Off = FMath::Abs(Scene.InView(Name, Name).Min.Y - 500); Off < Best)
			{
				Best = Off;
				Label = Key;
			}
		}
		const FString Row = TEXT("check ") + Label;
		ScrollRowTo(Scene, Row, .6f);
		KeepsRow(Scene, TEXT("Character"), Row, nullptr);
		// Switched: nothing is built, and it is the row that is kept now.
		const bool bWas = Scene.Page()->GetCheck(Label)->IsChecked();
		const int32 Built = Scene.Page()->GetBuildCount();
		const float Offset = Scene.Page()->GetScrollBox()->GetOffsetPx();
		Scene.Click(Scene.Page()->GetCheck(Label).ToSharedRef(), 8);
		Frames(Scene, 2);
		TestTrue(TEXT("Character: the option switched"), Scene.Page()->GetCheck(Label)->IsChecked() != bWas);
		TestEqual(TEXT("Character: an option builds nothing"), Scene.Page()->GetBuildCount(), Built);
		TestEqual(TEXT("Character: an option, the same scroll position"), Scene.Page()->GetScrollBox()->GetOffsetPx(), Offset);
		TestEqual(TEXT("Character: the option is the row kept"), Scene.Page()->TakePlace().Row, Row);
		KeepsRow(Scene, TEXT("Character, the option switched"), Row, nullptr);
		// From the end, every scale stays at the end.
		Scene.Page()->GetScrollBox()->SetOffsetPx(Scene.Page()->GetScrollBox()->MaxOffsetPx());
		Frames(Scene, 2);
		for (const int32 Step : {80, 120, 100})
		{
			PersonalUIScale::Save(Step);
			Frames(Scene, 8);
			const TSharedPtr<SPersonalUIScrollBox> Box = Scene.Page()->GetScrollBox();
			TestTrue(FString::Printf(TEXT("Character, %d%%: still at the end (%.0f of %.0f)"), Step, Box->GetOffsetPx(), Box->MaxOffsetPx()), Box->GetOffsetPx() >= Box->MaxOffsetPx() - 3.f);
		}
	}

	// 2. Keybinds.
	{
		FConfigScene Scene(*this, TEXT("PersonalUIScaleKeybindsScroll"), EPersonalUISettingsPage::Keybinds);
		Scene.bDeskLate = true;
		Scene.Frame();
		if (!TestTrue(TEXT("Keybinds"), Scene.Page().IsValid()))
		{
			return true;
		}
		// The group with the most rows, picked as a click on it does: from its top.
		const int32 Group = PersonalUIKeybinds::GroupShortcutBars;
		Scene.Page()->ShowKeyGroup(Group);
		Frames(Scene, 2);
		TestTrue(TEXT("Keybinds: the group scrolls"), Scene.Page()->GetScrollBox()->IsNeeded());
		const TArray<PersonalUIKeybinds::FCommand> Commands = PersonalUIKeybinds::CommandsOf(Group);
		const int32 Index = 30;
		if (!TestTrue(TEXT("Keybinds: the group has the row"), Commands.IsValidIndex(Index)))
		{
			return true;
		}
		const FString Row = FString::Printf(TEXT("row ground %d"), Index);
		auto SameGroup = [&Scene, &Commands, this, Group](int32 Selected)
		{
			return [&Scene, &Commands, this, Group, Selected](const FString& At)
			{
				TestEqual(At + TEXT(": the same group"), Scene.Page()->GetKeyGroup(), Group);
				const TSharedPtr<SKbRowGround> Ground = Scene.Page()->GetKeyRow(Commands[Selected].Key);
				TestTrue(At + TEXT(": the same row selected"), Ground && Ground->IsSelected());
			};
		};
		// The selected row out of view (the first row in view is kept), then the row itself selected.
		PersonalUIKeybinds::SelectCommand(Commands[0].Key);
		ScrollRowTo(Scene, Row, .6f);
		TestNotEqual(TEXT("Keybinds: the selected row out of view is not the row kept"), Scene.Page()->TakePlace().Row, FString(TEXT("row ground 0")));
		KeepsRow(Scene, TEXT("Keybinds"), Row, SameGroup(0));
		PersonalUIKeybinds::SelectCommand(Commands[Index].Key);
		Frames(Scene, 1);
		TestEqual(TEXT("Keybinds: the selected row in view is the row kept"), Scene.Page()->TakePlace().Row, Row);
		KeepsRow(Scene, TEXT("Keybinds, the row selected"), Row, SameGroup(Index));
		// A key file loaded and Defaults: nothing built, the same place, group and selected row.
		FString Error;
		const FString File = PersonalUIKeybinds::SavePath(TEXT("Scroll"));
		TestTrue(TEXT("Keybinds: a key file saved"), PersonalUIKeybinds::SaveFile(File, Error));
		for (const TCHAR* Change : {TEXT("Load File..."), TEXT("Defaults")})
		{
			const FString What = FString(TEXT("Keybinds, ")) + Change;
			const int32 Built = Scene.Page()->GetBuildCount(), Updates = Scene.Page()->GetKeybindsUpdates();
			const float Offset = Scene.Page()->GetScrollBox()->GetOffsetPx();
			if (FCString::Strcmp(Change, TEXT("Defaults")) == 0)
			{
				PersonalUIKeybinds::Defaults(TEXT("test"));
			}
			else
			{
				TestTrue(What + TEXT(": loaded"), PersonalUIKeybinds::LoadFile(File, Error));
			}
			Frames(Scene, 3);
			TestTrue(What + TEXT(": the page updated"), Scene.Page()->GetKeybindsUpdates() > Updates);
			TestEqual(What + TEXT(": nothing built"), Scene.Page()->GetBuildCount(), Built);
			TestEqual(What + TEXT(": the same scroll position"), Scene.Page()->GetScrollBox()->GetOffsetPx(), Offset);
			SameGroup(Index)(What);
		}
		// A group picked in the frame the scale changes: the group, from its top.
		const int32 Other = 1;
		Scene.Page()->ShowKeyGroup(Other);
		PersonalUIScale::Save(110);
		Frames(Scene, 8);
		TestEqual(TEXT("Keybinds: the group picked as the scale changed"), Scene.Page()->GetKeyGroup(), Other);
		TestEqual(TEXT("Keybinds: from its top"), Scene.Page()->GetScrollBox()->GetOffsetPx(), 0.f);
		// Set Key... in the frame the scale changes: the command's group, its row in view.
		PersonalUIKeybinds::FocusCommand(Commands[Index].Key, TEXT("test"));
		PersonalUIScale::Save(100);
		Frames(Scene, 8);
		TestEqual(TEXT("Keybinds: Set Key...: the command's group"), Scene.Page()->GetKeyGroup(), Group);
		const FIntRect R = Scene.InView(Row, Row);
		TestTrue(FString::Printf(TEXT("Keybinds: Set Key...: its row in view (%d to %d of %d)"), R.Min.Y, R.Max.Y, Scene.Page()->GetScrollBox()->ViewPx()),
			R.Height() > 0 && R.Min.Y >= 0 && R.Max.Y <= Scene.Page()->GetScrollBox()->ViewPx());
		TestTrue(TEXT("Keybinds: Set Key...: its cell waits for a key"), PersonalUIKeybinds::IsCapturing(Commands[Index].Key, PersonalUIKeybinds::SlotKey1));
	}
	TestEqual(TEXT("no notice"), Notices.Num(), 0);
	return true;
}

// Interface Scale fixes: the Shortcut Menu's own sizes round a half up at its effective percent, as before the Interface Scale build; the Auxiliary Menu and every
// other size round a half to even.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIScaleShortcutRoundingTest, "ACE.Personal.UI.Scale.ShortcutRounding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIScaleShortcutRoundingTest::RunTest(const FString& Parameters)
{
	namespace Grid = PersonalUISlotGrid;
	int32 Wrong = 0;
	for (int32 Percent = 40; Percent <= 240; ++Percent)
	{
		for (int32 HalfCss = 1; HalfCss <= 800; ++HalfCss)
		{
			const float Css = HalfCss / 2.f;
			Wrong += PersonalUISizes::CssPxHalfUp(Css, Percent) != FMath::RoundToInt(Css * Percent / 100.f) ? 1 : 0;
		}
	}
	TestEqual(TEXT("the Shortcut Menu's rounding is the one from before the Interface Scale build"), Wrong, 0);
	TestEqual(TEXT("3 css px at 150%: 5 for the menu"), PersonalUISizes::CssPxHalfUp(3.f, 150), 5);
	TestEqual(TEXT("11 css px at 150%: 17 for the menu"), PersonalUISizes::CssPxHalfUp(11.f, 150), 17);
	TestEqual(TEXT("11 css px at 150%: 16 for the interface"), PersonalUISizes::CssPx(11.f, 150), 16);
	for (const int32 Percent : {80, 85, 95, 100, 105, 115, 120, 130, 150, 165, 200})
	{
		auto Up = [Percent](float Css) { return FMath::RoundToInt(Css * Percent / 100.f); };
		const FString At = FString::Printf(TEXT("%d%%: "), Percent);
		TestEqual(At + TEXT("the menu's slot"), Grid::SlotPx(Percent, true), Up(Grid::SlotCss));
		TestEqual(At + TEXT("its gap"), Grid::GapPx(Percent, true), Up(Grid::GapCss));
		TestEqual(At + TEXT("its eight slots' width"), Grid::EightWidePx(Percent, true), Up(350.f));
		const PersonalUIShortcutBarsWidgets::FLayoutPx L = PersonalUIShortcutBarsWidgets::Layout(Percent, false, 3);
		TestEqual(At + TEXT("the menu laid out with them: a slot"), L.Slots[0].Width(), Up(Grid::SlotCss));
		TestEqual(At + TEXT("the pitch"), L.Slots[1].Min.X - L.Slots[0].Min.X, Up(Grid::SlotCss) + Up(Grid::GapCss));
		TestEqual(At + TEXT("the head"), L.Head.Height(), Up(Grid::HeadCss));
		if (PersonalUISizes::IsStep(Percent))
		{
			const PersonalUIShortcutBarsWidgets::FLayoutPx Aux = PersonalUIShortcutBarsWidgets::Layout(Percent, true, 2);
			TestEqual(At + TEXT("the Auxiliary Menu's box as wide as an 8-slot pack window's inside"), Aux.Box.Width(), Grid::EightWidePx(Percent));
		}
	}
	return true;
}

// What a change of step costs: 100 to 117 and back, with every picture of the manifest asked for first (the most a session can have).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIScaleStepChangeTest, "ACE.Personal.UI.Scale.StepChange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIScaleStepChangeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIScaleTests;
	FStepScope Scope;
	FPersonalUIStyle::SetDataDirForTests(FString());
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	PersonalUIScale::SetTestStep(100);
	for (const FName& Name : ResampledPieces())
	{
		Style.GetBrush(Name);
	}
	TArray<FString> Lines;
	for (const int32 Step : {117, 100, 117, 100})
	{
		const double Start = FPlatformTime::Seconds();
		PersonalUIScale::SetTestStep(Step);
		const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
		const FPersonalUIStyle::FStepChange& C = Style.LastStepChange();
		FString Kept;
		for (const TPair<int32, int64>& Set : Style.TextureBytes())
		{
			Kept += FString::Printf(TEXT(" %s %.1f MB;"), Set.Key ? *FString::FromInt(Set.Key) : TEXT("resampled"), Set.Value / 1048576.0);
		}
		Lines.Add(FString::Printf(TEXT("to %d%%: %.1f ms in all (the style's change %.1f ms: %d resampled from %d, read and resample %.1f ms, textures %.1f ms); kept:%s"), Step, Ms,
			C.TotalMs, C.Resampled, C.Source, C.ResampleMs, C.UploadMs, *Kept));
		TestTrue(FString::Printf(TEXT("to %d%% within 500 ms"), Step), Ms < 500.0);
	}
	for (const FString& Line : Lines)
	{
		AddInfo(TEXT("Step change ") + Line);
		UE_LOG(LogTemp, Display, TEXT("PersonalUIScaleTests: step change %s"), *Line);
	}
	return true;
}

// Package check (2026-12-12): the drop-down's arrow whole and drawn once at every step: it is in the stretched middle of its art, which is drawn a
// few rows higher or lower than it is (at 80% 46 rows for 45, at 120% 66 for 67). Every other framed piece with the same pad (12 css px) at
// its own height: no row that differs from both its neighbors is repeated or left out. The double rule and the slider's track (no margins
// above and under): their art's own height at every step, whatever the height of their box.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIScaleWholeArtTest, "ACE.Personal.UI.Scale.WholeArt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIScaleWholeArtTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIScaleTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FStepScope Scope;
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	const float Pad12 = 12.f;
	auto Diff = [](const TArray<uint8>& Art, FIntPoint Size, int32 Row, int32 Other)
	{
		// The largest difference of two rows' colors, each by its own alpha.
		float Most = 0.f;
		for (int32 X = 0; X < Size.X; ++X)
		{
			const uint8* A = &Art[(Row * Size.X + X) * 4];
			const uint8* B = &Art[(Other * Size.X + X) * 4];
			for (int32 C = 0; C < 3; ++C)
			{
				Most = FMath::Max(Most, FMath::Abs(A[C] * A[3] - B[C] * B[3]) / 255.f);
			}
		}
		return Most;
	};
	int32 Arrows = 0, Others = 0, Stretched = 0;
	for (const FName& Name : Style.PieceNames())
	{
		const FPersonalUIStyle::FPiece* Piece = Style.FindPiece(Name);
		if (!Piece || Piece->Kind != FPersonalUIStyle::EKind::NineSlice || Piece->PadCss != Pad12)
		{
			continue;
		}
		const bool bDrop = Name.ToString().StartsWith(TEXT("drop_"));
		const float HeightCss = float(Piece->Steps[100].Size.Y) - 2.f * Pad12;
		for (int32 Step = PersonalUISizes::MinStep; Step <= PersonalUISizes::MaxStep; ++Step)
		{
			const FString At = FString::Printf(TEXT("%s at %d%%"), *Name.ToString(), Step);
			const int32 Set = Style.SetAt(Name, Step);
			const FMargin Px = Piece->Steps[Set].MarginsPx;
			const int32 Pad = FMath::RoundToInt(Pad12 * Set / 100.f);
			const int32 DestH = PersonalUISizes::CssPx(HeightCss, Step) + 2 * Pad;
			TArray<uint8> Art;
			FIntPoint Size;
			if (!TestTrue(At + TEXT(": its art"), Style.DrawnPixels(Name, Step, Art, Size)))
			{
				return false;
			}
			TArray<int32> Rows;
			const int32 Top = FMath::RoundToInt(Px.Top), Bottom = Size.Y - FMath::RoundToInt(Px.Bottom);
			if (bDrop && DestH != Size.Y)
			{
				Rows = FPersonalUIStyle::WholeRows(Art, Size, Px, Pad, DestH);
				++Arrows;
			}
			else
			{
				// As Slate draws a framed piece: the margins as they are, the middle stretched, the nearest row.
				const int32 Zone = Bottom - Top, Drawn = DestH - (Size.Y - Zone);
				for (int32 Y = 0; Y < DestH; ++Y)
				{
					Rows.Add(Y < Top ? Y : Y >= Top + Drawn ? Y - Drawn + Zone : Top + FMath::FloorToInt((Y - Top + 0.5f) * Zone / Drawn));
				}
				++Others;
			}
			Stretched += DestH != Size.Y ? 1 : 0;
			TestEqual(At + TEXT(": a row for every pixel"), Rows.Num(), DestH);
			FString Wrong;
			for (int32 Y = 0; Y < Size.Y; ++Y)
			{
				const int32 Times = Rows.FilterByPredicate([Y](int32 R) { return R == Y; }).Num();
				const bool bSign = Y > 0 && Y < Size.Y - 1 && Diff(Art, Size, Y, Y - 1) > 14.f && Diff(Art, Size, Y, Y + 1) > 14.f;
				const bool bMargin = Y < Top || Y >= Bottom;
				if ((bSign || bMargin) && Times != 1)
				{
					Wrong += FString::Printf(TEXT(" row %d drawn %d times"), Y, Times);
				}
			}
			for (int32 I = 1; I < Rows.Num(); ++I)
			{
				Wrong += Rows[I] < Rows[I - 1] ? FString::Printf(TEXT(" row %d after %d"), Rows[I], Rows[I - 1]) : FString();
			}
			TestTrue(At + TEXT(": drawn 1:1") + Wrong, Wrong.IsEmpty());
			if (bDrop)
			{
				// What the widget draws is that picture.
				PersonalUIScale::SetTestStep(Step);
				const FPersonalUIStyle::FDrawn D = Style.DrawnWhole(Name, PersonalUISizes::CssPx(HeightCss, Step));
				TestTrue(At + TEXT(": the picture drawn has the widget's height"), !D.bFallback && D.Size.Y == DestH && FMath::RoundToInt(D.Brush->ImageSize.Y) == DestH);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d drop-down pictures made, %d other looks drawn as Slate does; %d not at their art's height"), Arrows, Others, Stretched));
	TestTrue(TEXT("the drop-downs' eight looks and the buttons were there"), Arrows > 200 && Others > 500);
	// Check 78 fixes 2 (2026-12-12): the submenu arrow of a right-click menu's row (no pad, alone on a clear ground): the picture the row
	// draws is as high as the row, so nothing is stretched, and has every row of the arrow once. The menus' other framed pieces (rows,
	// frames) have nothing in their stretched middle that a repeated or left out row would show on.
	int32 Submenu = 0;
	for (int32 Step = PersonalUISizes::MinStep; Step <= PersonalUISizes::MaxStep; ++Step)
	{
		PersonalUIScale::SetTestStep(Step);
		const FString At = FString::Printf(TEXT("menu_arrow at %d%%"), Step);
		const int32 RowH = PersonalUISizes::Px(PersonalUISizes::ESize::MenuRowHeight, Step);
		const FPersonalUIStyle::FDrawn D = SPersonalUIMenuRow::ArrowDrawn(RowH);
		TestTrue(At + FString::Printf(TEXT(": the picture drawn (%d high) has the row's height (%d)"), D.Size.Y, RowH),
			!D.bFallback && D.Size.Y == RowH && FMath::RoundToInt(D.Brush->ImageSize.Y) == RowH);
		TArray<uint8> Art;
		FIntPoint Size;
		if (!TestTrue(At + TEXT(": its art"), Style.DrawnPixels(TEXT("menu_arrow"), Step, Art, Size)))
		{
			return false;
		}
		if (RowH != Size.Y)
		{
			++Submenu;
			const TArray<int32> Rows = FPersonalUIStyle::WholeRows(Art, Size, Style.FindPiece(TEXT("menu_arrow"))->Steps[Style.SetAt(TEXT("menu_arrow"), Step)].MarginsPx, 0, RowH);
			TestEqual(At + TEXT(": a row for every pixel"), Rows.Num(), RowH);
			FString Wrong;
			int32 Seen = 0;
			for (int32 Y = 0; Y < Size.Y; ++Y)
			{
				bool bArrow = false;
				for (int32 X = 0; X < Size.X && !bArrow; ++X)
				{
					bArrow = Art[(Y * Size.X + X) * 4 + 3] > 0;
				}
				Seen += bArrow ? 1 : 0;
				const int32 Times = Rows.FilterByPredicate([Y](int32 R) { return R == Y; }).Num();
				Wrong += bArrow && Times != 1 ? FString::Printf(TEXT(" row %d drawn %d times"), Y, Times) : FString();
			}
			TestTrue(At + TEXT(": the arrow drawn 1:1") + Wrong, Wrong.IsEmpty() && Seen > 4);
		}
	}
	TestTrue(TEXT("the submenu arrow's pictures were made"), Submenu > 30);
	for (const FName& Name : Style.PieceNames())
	{
		const FPersonalUIStyle::FPiece* Piece = Style.FindPiece(Name);
		if (!Piece || Piece->Kind != FPersonalUIStyle::EKind::NineSlice || !Name.ToString().StartsWith(TEXT("menu_")) || Name == TEXT("menu_arrow"))
		{
			continue;
		}
		for (const int32 Step : {80, 100, 120})
		{
			TArray<uint8> Art;
			FIntPoint Size;
			const FString At = FString::Printf(TEXT("%s at %d%%"), *Name.ToString(), Step);
			if (TestTrue(At + TEXT(": its art"), Style.DrawnPixels(Name, Step, Art, Size)))
			{
				const FMargin Px = Piece->Steps[Step].MarginsPx;
				FString Signs;
				for (int32 Y = FMath::RoundToInt(Px.Top); Y < Size.Y - FMath::RoundToInt(Px.Bottom); ++Y)
				{
					Signs += Diff(Art, Size, Y, Y - 1) > 14.f && Diff(Art, Size, Y, Y + 1) > 14.f ? FString::Printf(TEXT(" row %d"), Y) : FString();
				}
				TestTrue(At + TEXT(": nothing in its stretched middle") + Signs, Signs.IsEmpty());
			}
		}
	}
	for (int32 Step = PersonalUISizes::MinStep; Step <= PersonalUISizes::MaxStep; ++Step)
	{
		PersonalUIScale::SetTestStep(Step);
		for (const TPair<const TCHAR*, float>& Each : {TPair<const TCHAR*, float>(TEXT("rule"), 6.f), TPair<const TCHAR*, float>(TEXT("slider_track"), 22.f)})
		{
			const int32 Art = Style.ManifestSizeAt(Each.Key, Step).Y - 2 * Style.PadPx(Each.Key);
			const int32 Box = PersonalUISizes::CssPx(Each.Value, Step);
			for (const int32 H : {Box - 1, Box, Box + 1})
			{
				const FIntPoint Span = PersonalUIControlsData::ArtSpanPx(Style.Drawn(Each.Key), H);
				TestEqual(FString::Printf(TEXT("%s at %d%% in a box %d high: its art's height"), Each.Key, Step, H), Span.Y, Art);
				TestTrue(FString::Printf(TEXT("%s at %d%% in a box %d high: on its middle"), Each.Key, Step, H), FMath::Abs(2 * Span.X + Span.Y - H) <= 1);
			}
		}
	}
	return true;
}

#endif
