// Settings fixes (2026-11-28): the four faults gvbz found in game after Settings run 1, each tested as the player meets it.
// - SliderDrag: an opacity slider dragged with the mouse writes nothing and builds nothing at its steps; the value is in effect at
//   once and saved once when the press ends. The Chat and Config sliders write nothing either.
// - MainWindowOpacity (run 2): the window's ground runs under the tab rows; its layers fade together by the same share from top to
//   bottom; the tabs are their frames and labels (solid) over the ground (35% black behind an unselected one). Not pinned, pinned
//   with Quick-show held, pinned; at 100%, 50% and 20%.
// - TargetBarOpacity (run 2): the whole ground picture fades (the middle, the stance picture, the bag); the gold lines, a gem and the
//   frame do not. At every step.
// - GamePlayClicks: a click sent through the widget on each of the six Game Play buttons reaches retail's action with retail's
//   options panel closed, as it is in play.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "ACEPlayerController.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Input/Events.h"
#include "Input/HittestGrid.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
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
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIFadePieces.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "Personal/UI/PersonalUISettingsSave.h"
#include "Personal/UI/PersonalUITerrainOverlay.h"
#include "ACERuntimeOptions.h"
#include "ACECharacterOptions.h"
#include "ACERetailChat.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

namespace PersonalUISettingsFixesTests
{
	using PersonalUIInterfaceLook::EOpacity;

	/** A settings file of its own that is never written to disk, and a fake client: nothing reaches the player's settings. */
	struct FLookFile
	{
		FString PreviousIni;
		FConfigFile File;
		PersonalUISettings::FEnv Env;
		TArray<FString> Retail;
		FVector2D ChatOpacity = FVector2D(.5f, 1.f);

		FLookFile()
		{
			PreviousIni = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUISettingsFixes.ini");
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			Env.ChatOpacity = [this] { return ChatOpacity; };
			Env.SetChatOpacity = [this](float I, float A) { ChatOpacity = FVector2D(I, A); Retail.Add(TEXT("chat opacity")); };
			Env.SetChatFilters = [this](const TArray<uint64>&) { Retail.Add(TEXT("chat filters")); };
			PersonalUISettings::SetEnvForTests(&Env);
		}

		~FLookFile()
		{
			PersonalUIInterfaceLook::SavePending();
			PersonalUISettings::SetEnvForTests(nullptr);
			GGameUserSettingsIni = PreviousIni;
		}

		static int32 Stored(EOpacity Which)
		{
			int32 V = -1;
			GConfig->GetInt(TEXT("Personal.UI"), PersonalUIInterfaceLook::OpacityKey(Which), V, GGameUserSettingsIni);
			return V;
		}
	};

	// --- Hit testing as Slate does it (no renderer needed), as in the menu window tests -------------------------------------------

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

		/** The pointer moved with the button held: the widget that took the press gets it (it has the mouse captured). */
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
	};

	FIntPoint Middle(const FIntRect& R)
	{
		return R.Min + R.Size() / 2;
	}

	FIntRect PlacedRect(const TSharedRef<SPersonalUISettingsPage>& Page, const FString& Name)
	{
		const FIntRect* R = Page->GetPlaced().Find(Name);
		return R ? *R : FIntRect();
	}

	// --- Pictures ------------------------------------------------------------------------------------------------------------------

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[FMath::Clamp(Y, 0, H - 1) * W + FMath::Clamp(X, 0, W - 1)]; }
	};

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

	/** The same widget over black and over white. */
	struct FPair
	{
		FPicture OverBlack;
		FPicture OverWhite;

		/** The scene's share at a pixel: 0 where the pieces are solid, 1 where nothing is drawn (the white less the black, per channel). */
		float Through(FIntPoint P) const
		{
			const FColor B = OverBlack.At(P.X, P.Y), Wt = OverWhite.At(P.X, P.Y);
			return ((int32(Wt.R) - B.R) + (int32(Wt.G) - B.G) + (int32(Wt.B) - B.B)) / (3.f * 255.f);
		}

		/** The least share in a box (the solid core of a label's glyphs). */
		float LeastThrough(const FIntRect& R) const
		{
			float Least = 1.f;
			for (int32 Y = R.Min.Y; Y < R.Max.Y; ++Y)
			{
				for (int32 X = R.Min.X; X < R.Max.X; ++X)
				{
					Least = FMath::Min(Least, Through(FIntPoint(X, Y)));
				}
			}
			return Least;
		}
	};

	/** The pictures go to Saved/Automation/PersonalUISettingsFixes (the report shows them). */
	void SavePng(const FString& Name, const FPicture& Picture)
	{
		TArray<FColor> Opaque = Picture.Pixels;
		for (FColor& P : Opaque)
		{
			P.A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Picture.W, Picture.H, Opaque, Png);
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUISettingsFixes") / Name + TEXT(".png");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		FFileHelper::SaveArrayToFile(Png, *Path);
	}

	FPair RenderPair(TFunction<TSharedRef<SWidget>()> Make, FIntPoint Size)
	{
		static const FSlateColorBrush Black(FLinearColor::Black);
		static const FSlateColorBrush White(FLinearColor::White);
		FPair Out;
		for (int32 I = 0; I < 2; ++I)
		{
			const TSharedRef<SWidget> Root = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(I == 0 ? &Black : &White).Padding(0.f)]
				+ SOverlay::Slot()[Make()];
			Render(Root, Size);
			(I == 0 ? Out.OverBlack : Out.OverWhite) = Render(Root, Size);
		}
		return Out;
	}

	/** The control: a plain black fill at a share, rendered the same way (what "faded" must look like). */
	float ControlThrough(float Share)
	{
		static const FSlateColorBrush WhiteBrush(FLinearColor::White);
		const FPair P = RenderPair([Share] { return TSharedRef<SWidget>(SNew(SBorder).BorderImage(&WhiteBrush).BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, Share)).Padding(0.f)); },
			FIntPoint(8, 8));
		return P.Through(FIntPoint(4, 4));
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

	/** The menu fixture of the menu window tests: its own window save file, every window closed after. */
	struct FDeskFixture
	{
		FString Path;
		explicit FDeskFixture(const TCHAR* Name)
		{
			Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIMenu") / Name;
			IFileManager::Get().Delete(*Path, false, true, true);
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::SetSavePathForTests(Path);
			PersonalUIMenu::RegisterKeys();
		}
		~FDeskFixture()
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
			FPersonalNewInterface::SetActive(false);
		}
	};
}

// 1. The opacity sliders: a drag's steps write nothing to the settings file and build no page or window again; the value shown and
// the windows' look follow at once; the press's end saves once (also a click on the track). A page closed during a drag saves what was
// set. UI fixes (2026-12-08): the Chat and Config sliders take effect during the drag, nothing built again, and the settings file is
// written once, a second after the drag (not during it).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsSliderDragTest, "ACE.Personal.UI.Settings.SliderDrag",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsSliderDragTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsFixesTests;
	FLookFile Look;
	PersonalUIScale::SetTestStep(100);
	const float MasterBefore = PersonalUISettingsConfig::Value(TEXT("MasterVolume"));
	double Clock = 1000.0;
	PersonalUISettingsSave::SetClockForTests([&Clock] { return Clock; });
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); PersonalUISettingsConfig::SetValue(TEXT("MasterVolume"), MasterBefore); PersonalUISettingsSave::SaveNow(TEXT("test"));
		PersonalUISettingsSave::SetClockForTests(nullptr); };
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Settings"));
	const FIntPoint Size = FPersonalUIPageArea::SectionBodyPx(Section, 100);
	const TSharedRef<SPersonalUIWindow> MainLook = SNew(SPersonalUIWindow).bMainWindowOpacity(true);

	{
		// 2026-11-30 (gvbz, audit): the Interface group is on the Config page, at the end of its scroll box; no Target Bar Opacity.
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
		FHitScene Scene(SNew(SPersonalUIScaler)[Page], Size);
		Scene.Paint();
		if (Page->GetScrollBox())
		{
			Page->GetScrollBox()->SetOffsetPx(Page->GetScrollBox()->MaxOffsetPx());
			Scene.Paint();
			// After-merge build 4a: Cooldown Timers made the Shortcut Menu Options one row longer, so at the end of the scroll box the first
			// opacity slider is above the view: scrolled back until it shows.
			const TSharedPtr<SPersonalUISlider> First = Page->GetSlider(TEXT("Main Window Opacity"));
			// Map build 3: Rotate Compass with Character made the group another row longer, so the slider can be wholly above the view
			// (not drawn, with no place to read): scrolled back a row at a time until it is drawn, then to the view's top.
			for (int32 Try = 0; First && Try < 12 && RectOf(First).Width() <= 40 && Page->GetScrollBox()->GetOffsetPx() > 0.f; ++Try)
			{
				Page->GetScrollBox()->SetOffsetPx(FMath::Max(0.f, Page->GetScrollBox()->GetOffsetPx() - 32.f));
				Scene.Paint();
			}
			const int32 Above = First ? RectOf(Page->GetScrollBox()).Min.Y - RectOf(First).Min.Y : 0;
			if (Above > 0)
			{
				Page->GetScrollBox()->SetOffsetPx(Page->GetScrollBox()->GetOffsetPx() - float(Above));
				Scene.Paint();
			}
		}
		const int32 Built = Page->GetBuildCount();
		TestFalse(TEXT("no Target Bar Opacity slider"), Page->GetSlider(TEXT("Target Bar Opacity")).IsValid());
		const TPair<const TCHAR*, EOpacity> Sliders[] = {{TEXT("Main Window Opacity"), EOpacity::MainWindow}, {TEXT("Pack Window Opacity"), EOpacity::PackWindow}};
		for (const TPair<const TCHAR*, EOpacity>& Each : Sliders)
		{
			const FString Label = Each.Key;
			const EOpacity Which = Each.Value;
			const TSharedPtr<SPersonalUISlider> Slider = Page->GetSlider(Label);
			const FIntRect Track = RectOf(Slider);
			if (!TestTrue(Label + TEXT(": the slider"), Slider.IsValid() && Track.Width() > 40))
			{
				continue;
			}
			const int32 SavesBefore = PersonalUIInterfaceLook::SaveCountForTests();
			const int32 StoredBefore = FLookFile::Stored(Which);
			const int32 Y = Middle(Track).Y;
			const TSharedPtr<SWidget> Took = Scene.Press(FIntPoint(Track.Min.X + 30, Y));
			TestTrue(Label + TEXT(": the press is the slider's"), Took == Slider);
			int32 Steps = 0, Changes = 0, Last = PersonalUIInterfaceLook::GetOpacity(Which);
			bool bWrote = false, bBuilt = false, bFollows = true;
			for (int32 X = Track.Min.X + 30; X < Track.Max.X - 10; X += 7)
			{
				Scene.Move(FIntPoint(X, Y));
				++Steps;
				const int32 Now = PersonalUIInterfaceLook::GetOpacity(Which);
				Changes += Now != Last ? 1 : 0;
				Last = Now;
				bWrote |= PersonalUIInterfaceLook::SaveCountForTests() != SavesBefore || FLookFile::Stored(Which) != StoredBefore;
				bBuilt |= Page->GetBuildCount() != Built || Page->GetSlider(Label) != Slider;
				// What the page shows (its value text reads this) and the windows' look follow the handle at once.
				bFollows &= Now == FMath::RoundToInt(Slider->GetValue());
				if (Which == EOpacity::MainWindow)
				{
					bFollows &= FMath::IsNearlyEqual(MainLook->BackgroundAlpha(), Now / 100.f);
				}
				else
				{
					bFollows &= FMath::IsNearlyEqual(PersonalUIInterfaceLook::Alpha(Which), Now / 100.f);
				}
			}
			TestTrue(FString::Printf(TEXT("%s: the value changed at the steps (%d changes in %d steps)"), *Label, Changes, Steps), Changes > 30);
			TestFalse(Label + TEXT(": no step wrote the settings file"), bWrote);
			TestFalse(Label + TEXT(": no step built the page again"), bBuilt);
			TestTrue(Label + TEXT(": the value shown and the look follow at once"), bFollows);
			TestTrue(Label + TEXT(": not saved while held"), PersonalUIInterfaceLook::HasUnsaved(Which));
			Scene.Release(FIntPoint(Track.Max.X - 10, Y));
			TestEqual(Label + TEXT(": the press's end saves once"), PersonalUIInterfaceLook::SaveCountForTests(), SavesBefore + 1);
			TestEqual(Label + TEXT(": the saved value is the shown one"), FLookFile::Stored(Which), PersonalUIInterfaceLook::GetOpacity(Which));
			TestFalse(Label + TEXT(": nothing left unsaved"), PersonalUIInterfaceLook::HasUnsaved(Which));
			// A click on the track: the handle jumps there, saved once.
			const int32 SavesClick = PersonalUIInterfaceLook::SaveCountForTests();
			Scene.Click(FIntPoint(Track.Min.X + Track.Width() / 3, Y));
			TestEqual(Label + TEXT(": a click on the track saves once"), PersonalUIInterfaceLook::SaveCountForTests(), SavesClick + 1);
			TestEqual(Label + TEXT(": at the clicked value"), FLookFile::Stored(Which), FMath::RoundToInt(Slider->GetValue()));
			TestEqual(Label + TEXT(": no page built at all"), Page->GetBuildCount(), Built);
		}
		// A page closed during a drag: what was set is saved.
		const FIntRect Track = RectOf(Page->GetSlider(TEXT("Main Window Opacity")));
		Scene.Press(FIntPoint(Track.Min.X + 30, Middle(Track).Y));
		Scene.Move(FIntPoint(Track.Min.X + 90, Middle(Track).Y));
		TestTrue(TEXT("dragged, not saved yet"), PersonalUIInterfaceLook::HasUnsaved(EOpacity::MainWindow));
		Scene.Handler.Reset();
		Scene.Window->SetContent(SNullWidget::NullWidget);
	}
	TestFalse(TEXT("the page closed during a drag: saved"), PersonalUIInterfaceLook::HasUnsaved(EOpacity::MainWindow));
	TestEqual(TEXT("the page closed during a drag: the value set"), FLookFile::Stored(EOpacity::MainWindow), PersonalUIInterfaceLook::GetOpacity(EOpacity::MainWindow));

	// Chat: the two sliders set the chat windows during the drag; nothing built.
	{
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Chat);
		FHitScene Scene(SNew(SPersonalUIScaler)[Page], Size);
		Scene.Paint();
		const int32 Built = Page->GetBuildCount();
		for (const TCHAR* Label : {TEXT("Inactive Opacity"), TEXT("Active Opacity")})
		{
			const FIntRect Track = PlacedRect(Page, TEXT("slider track ") + FString(Label));
			const int32 Saves = PersonalUIInterfaceLook::SaveCountForTests();
			Look.Retail.Reset();
			const FVector2D Before = PersonalUISettings::ChatOpacity();
			Scene.Press(FIntPoint(Track.Min.X + 20, Middle(Track).Y));
			for (int32 X = Track.Min.X + 20; X < Track.Max.X - 10; X += 9)
			{
				Scene.Move(FIntPoint(X, Middle(Track).Y));
				Page->Tick(Page->GetCachedGeometry(), 0.0, .016f);
			}
			Scene.Release(FIntPoint(Track.Max.X - 10, Middle(Track).Y));
			const FVector2D After = PersonalUISettings::ChatOpacity();
			TestFalse(FString(Label) + TEXT(": in effect"), After.Equals(Before, 1e-4f));
			TestTrue(FString(Label) + TEXT(": the chat windows follow the drag"), Look.Retail.Num() > 1);
			TestEqual(FString(Label) + TEXT(": no interface option saved"), PersonalUIInterfaceLook::SaveCountForTests(), Saves);
			TestEqual(FString(Label) + TEXT(": the page not built again"), Page->GetBuildCount(), Built);
		}
	}

	// Config: Master Volume follows the drag; nothing built again; the settings file written once, a second after the drag.
	{
		PersonalUISettingsSave::SaveNow(TEXT("test"));
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
		FHitScene Scene(SNew(SPersonalUIScaler)[Page], Size);
		Scene.Paint();
		const int32 Built = Page->GetBuildCount();
		const TSharedPtr<SPersonalUISlider> Slider = Page->GetSlider(TEXT("Master Volume"));
		const FIntRect Track = RectOf(Slider);
		if (TestTrue(TEXT("Config: Master Volume"), Slider.IsValid() && Track.Width() > 40))
		{
			const float Before = PersonalUISettingsConfig::Value(TEXT("MasterVolume"));
			const int32 Saves = PersonalUIInterfaceLook::SaveCountForTests();
			const int32 Writes = PersonalUISettingsSave::Writes();
			const TSharedPtr<SWidget> Took = Scene.Press(FIntPoint(Track.Max.X - 10, Middle(Track).Y));
			TestTrue(TEXT("Config: the press is the slider's"), Took == Slider);
			bool bFollows = true;
			for (int32 X = Track.Max.X - 10; X > Track.Min.X + 10; X -= 9)
			{
				Scene.Move(FIntPoint(X, Middle(Track).Y));
				Clock += .05;
				PersonalUISettingsSave::Tick();
				bFollows &= FMath::IsNearlyEqual(ACERuntimeOptions::Get(TEXT("MasterVolume")), Slider->GetValue(), .011f);
			}
			TestTrue(TEXT("Config: the volume in effect at every step of the drag"), bFollows);
			TestEqual(TEXT("Config: the settings file not written during the drag"), PersonalUISettingsSave::Writes(), Writes);
			Scene.Release(FIntPoint(Track.Min.X + 10, Middle(Track).Y));
			TestTrue(TEXT("Config: in effect"), !FMath::IsNearlyEqual(PersonalUISettingsConfig::Value(TEXT("MasterVolume")), Before));
			TestEqual(TEXT("Config: the page not built again"), Page->GetBuildCount(), Built);
			TestEqual(TEXT("Config: no interface option saved"), PersonalUIInterfaceLook::SaveCountForTests(), Saves);
			Clock += .5;
			PersonalUISettingsSave::Tick();
			TestEqual(TEXT("Config: not written half a second after the drag"), PersonalUISettingsSave::Writes(), Writes);
			Clock += .6;
			PersonalUISettingsSave::Tick();
			TestEqual(TEXT("Config: written once a second after the drag"), PersonalUISettingsSave::Writes(), Writes + 1);
		}
	}
	return true;
}

// HUD sizes side items (2026-11-29). The Config page has no Desktop UI Scale row (retail's own Config page keeps it; its value is not
// touched). A change on a Settings page keeps the scroll box where it was. The cause: a change that builds the page again (a drop-down's
// choice, Reset, Defaults, Apply, Browse...; Keybinds after a change of its draft; a display change kept or reverted) made a new scroll
// box and set its offset at once, before Slate had measured its content (that is done at the next layout pass): SetOffsetPx clamped the
// offset to a content of no height, 0, the top. The scroll box now keeps an offset asked before its content is measured, and the tick
// clamps it after. Each kind of control is changed through its widget with the page scrolled to its end; Config, Character, Chat and
// Keybinds (the Settings pages with a scroll box; Game Play has none).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsKeepScrollTest, "ACE.Personal.UI.Settings.KeepScroll",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsKeepScrollTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsFixesTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FLookFile Look;
	PersonalUIScale::SetTestStep(100);
	PersonalUISettingsConfig::FEnv ConfigEnv;
	ConfigEnv.SetEngine = [](const FString&, float, const FString&) {};
	ConfigEnv.SendOption = [](int32, bool) {};
	ConfigEnv.ResetRetail = [] {};
	PersonalUISettingsConfig::SetEnvForTests(&ConfigEnv);
	// UI fixes: a client's character options (a Character check box sends its option at once).
	uint32 O1 = ACECharacterOptions::Options1Default, O2 = ACECharacterOptions::Options2Default;
	Look.Env.Options1 = [&O1] { return O1; };
	Look.Env.Options2 = [&O2] { return O2; };
	Look.Env.SendOption = [&O1, &O2](int32 Option, bool bOn)
	{
		const FACECharacterOptionDesc* D = ACECharacterOptions::Find(Option);
		uint32& W = D->bInOptions2 ? O2 : O1;
		W = bOn ? (W | D->Flag) : (W & ~D->Flag);
	};
	// UI fixes: Defaults asks first: answered Defaults (Cancel on Keybinds, whose Defaults would make the default set the active keys).
	EPersonalUISettingsPage Asking = EPersonalUISettingsPage::Config;
	Look.Env.Ask = [&Asking](const FString&, const TArray<FString>&, TFunction<void(const FString&)> Answer)
	{
		Answer(Asking == EPersonalUISettingsPage::Keybinds ? TEXT("Cancel") : TEXT("Defaults"));
	};
	ON_SCOPE_EXIT
	{
		PersonalUISettingsConfig::SetEnvForTests(nullptr);
		PersonalUIKeybinds::ResetForTests();
		PersonalUIScale::SetTestStep(0);
	};
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Settings"));
	const FIntPoint Size = FPersonalUIPageArea::SectionBodyPx(Section, 100);

	// No Desktop UI Scale row.
	TestFalse(TEXT("Config: no Desktop UI Scale row in the page's rows"), PersonalUISettingsConfig::Rows().ContainsByPredicate([](const PersonalUISettingsConfig::FRow& R)
		{
			return R.Key == TEXT("DesktopUIScale");
		}));

	struct FPageRun
	{
		EPersonalUISettingsPage Page;
		const TCHAR* Name;
	};
	for (const FPageRun& Run : {FPageRun{EPersonalUISettingsPage::Config, TEXT("Config")}, FPageRun{EPersonalUISettingsPage::Character, TEXT("Character")},
		FPageRun{EPersonalUISettingsPage::Chat, TEXT("Chat")}, FPageRun{EPersonalUISettingsPage::Keybinds, TEXT("Keybinds")}})
	{
		const FString At = FString(Run.Name) + TEXT(": ");
		Asking = Run.Page;
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), Run.Page);
		FHitScene Scene(SNew(SPersonalUIScaler)[Page], Size);
		Scene.Paint();
		if (Run.Page == EPersonalUISettingsPage::Config)
		{
			bool bDesktop = false;
			for (const TPair<FString, FIntRect>& P : Page->GetPlaced())
			{
				bDesktop |= P.Key.Contains(TEXT("Desktop UI"), ESearchCase::IgnoreCase);
			}
			TestFalse(At + TEXT("no Desktop UI Scale on the page"), bDesktop || Page->GetSelect(TEXT("Desktop UI Scale")).IsValid() || Page->GetSelect(TEXT("Desktop UI scale")).IsValid());
		}
		if (Run.Page == EPersonalUISettingsPage::Keybinds)
		{
			// The group with the most rows (the Shortcut Menu's 66) so the box scrolls far.
			Page->ShowKeyGroup(PersonalUIKeybinds::GroupShortcutBars);
			Scene.Paint();
		}
		if (Run.Page == EPersonalUISettingsPage::Chat && Page->GetScrollBox() && !Page->GetScrollBox()->IsNeeded())
		{
			AddInfo(At + TEXT("its table fits its box at 100% (nothing to scroll)"));
			continue;
		}
		if (!TestTrue(At + TEXT("the scroll box scrolls"), Page->GetScrollBox() && Page->GetScrollBox()->IsNeeded()))
		{
			continue;
		}
		Page->GetScrollBox()->SetOffsetPx(Page->GetScrollBox()->MaxOffsetPx());
		Scene.Paint();
		const float End = Page->GetScrollBox()->GetOffsetPx();
		TestTrue(At + FString::Printf(TEXT("scrolled to its end (%.0f px)"), End), End > 0.f);
		auto BoxRect = [&Page]() { return RectOf(Page->GetScrollBox()); };
		auto InView = [&](const TSharedPtr<SWidget>& W)
		{
			const FIntRect R = RectOf(W), B = BoxRect();
			return W.IsValid() && R.Width() > 0 && R.Min.Y >= B.Min.Y && R.Max.Y <= B.Max.Y && R.Min.X >= B.Min.X && R.Max.X <= B.Max.X;
		};
		auto Kept = [&](const FString& What, bool bRebuilt)
		{
			for (int32 I = 0; I < 3; ++I)
			{
				Scene.Paint();
			}
			const float Now = Page->GetScrollBox() ? Page->GetScrollBox()->GetOffsetPx() : -1.f;
			const FString Text = At + What + FString::Printf(TEXT(": the scroll position kept (%.0f of %.0f, %s)"), Now, End, bRebuilt ? TEXT("the page built again") : TEXT("nothing built"));
			TestEqual(Text, Now, End);
			AddInfo(Text);
		};
		int32 Built = Page->GetBuildCount();
		// A check box (or a toggle), clicked.
		TSharedPtr<SPersonalUICheck> Check;
		for (const FString& Key : Page->GetCheckKeys())
		{
			if (InView(Page->GetCheck(Key)))
			{
				Check = Page->GetCheck(Key);
			}
		}
		if (Run.Page != EPersonalUISettingsPage::Keybinds && TestTrue(At + TEXT("a check box in view"), Check.IsValid()))
		{
			const bool bWas = Check->IsChecked();
			Scene.Click(Middle(FIntRect(RectOf(Check).Min, RectOf(Check).Min + FIntPoint(20, RectOf(Check).Height()))));
			TestTrue(At + TEXT("the check box changed"), Check->IsChecked() != bWas || !Check->IsEnabled());
			Kept(TEXT("a check box"), Page->GetBuildCount() != Built);
		}
		// A slider: a click on its track.
		TSharedPtr<SPersonalUISlider> Slider;
		for (const TPair<FString, FIntRect>& P : Page->GetPlaced())
		{
			const FString Key = P.Key.Replace(TEXT("content:"), TEXT(""));
			if (Key.StartsWith(TEXT("slider track ")) && InView(Page->GetSlider(Key.RightChop(13))))
			{
				Slider = Page->GetSlider(Key.RightChop(13));
			}
		}
		if (Run.Page == EPersonalUISettingsPage::Config && TestTrue(At + TEXT("a slider in view"), Slider.IsValid()))
		{
			const FIntRect T = RectOf(Slider);
			Scene.Click(FIntPoint(T.Min.X + T.Width() / 3, Middle(T).Y));
			Kept(TEXT("a slider"), Page->GetBuildCount() != Built);
		}
		// A drop-down: opened by a click, another choice picked (what a click on its row does). UI fixes: in effect at once, the select set
		// in place; nothing is built again.
		TSharedPtr<SPersonalUISelect> Select;
		for (const TPair<FString, FIntRect>& P : Page->GetPlaced())
		{
			const FString Key = P.Key.Replace(TEXT("content:"), TEXT(""));
			// Config's own choices (the page is built again by them); not the Interface and Shortcut Menu groups' (2026-11-30: on this page
			// too, in effect at once with no build).
			const bool bOwn = Key != TEXT("select Interface Scale") && Key != TEXT("select Background Color") && Key != TEXT("select Shortcut Menu Rows");
			if (bOwn && Key.StartsWith(TEXT("select ")) && InView(Page->GetSelect(Key.RightChop(7))))
			{
				Select = Page->GetSelect(Key.RightChop(7));
			}
		}
		// 2026-11-30: at the page's end only the Interface and Shortcut Menu groups' choices show; the page is scrolled to the last of its
		// own choices for this part (and back to its end after it).
		float SelectOffset = End;
		if (Run.Page == EPersonalUISettingsPage::Config && !Select.IsValid())
		{
			int32 Top = -1;
			FString Label;
			for (const TPair<FString, FIntRect>& P : Page->GetPlaced())
			{
				const FString Key = P.Key.Replace(TEXT("content:"), TEXT(""));
				// A choice's box ("select <label>"; "select label <label>" is its text), not one of the two moved groups'.
				const bool bOwn = !Key.StartsWith(TEXT("select label ")) && Key != TEXT("select Interface Scale") && Key != TEXT("select Background Color")
					&& Key != TEXT("select Shortcut Menu Rows");
				if (bOwn && Key.StartsWith(TEXT("select ")) && P.Value.Min.Y > Top)
				{
					Top = P.Value.Min.Y;
					Label = Key.RightChop(7);
				}
			}
			if (Top >= 0)
			{
				Page->GetScrollBox()->SetOffsetPx(FMath::Clamp(float(Top - 60), 0.f, Page->GetScrollBox()->MaxOffsetPx()));
				Scene.Paint();
				SelectOffset = Page->GetScrollBox()->GetOffsetPx();
				Select = InView(Page->GetSelect(Label)) ? Page->GetSelect(Label) : nullptr;
				AddInfo(At + FString::Printf(TEXT("scrolled to its own last choice, %s (%.0f px)"), *Label, SelectOffset));
			}
		}
		if (Run.Page == EPersonalUISettingsPage::Config && TestTrue(At + TEXT("a drop-down in view"), Select.IsValid()))
		{
			Built = Page->GetBuildCount();
			Scene.Click(Middle(RectOf(Select)));
			TestTrue(At + TEXT("the drop-down opened"), Select->IsOpen());
			Select->Pick(Select->GetSelected() == 0 ? 1 : 0);
			Page->Tick(Page->GetCachedGeometry(), 0.0, .016f);
			TestEqual(At + TEXT("UI fixes: nothing built again by the choice"), Page->GetBuildCount(), Built);
			for (int32 I = 0; I < 3; ++I)
			{
				Scene.Paint();
			}
			TestEqual(At + TEXT("a drop-down: the scroll position kept"), Page->GetScrollBox()->GetOffsetPx(), SelectOffset);
			Page->GetScrollBox()->SetOffsetPx(End);
			Scene.Paint();
		}
		// A field: its text changed.
		if (Run.Page == EPersonalUISettingsPage::Config)
		{
			const TSharedPtr<SPersonalUITextInput> Field = Page->GetField(TEXT("ScreenshotDirectory"));
			if (Field)
			{
				Field->SetText(FText::FromString(TEXT("C:/Shots")));
				Kept(TEXT("a field"), false);
			}
		}
		// The footer: Defaults alone (UI fixes), answered; nothing built again.
		TestFalse(At + TEXT("UI fixes: no Apply, no Reset"), Page->GetButton(TEXT("Apply")).IsValid() || Page->GetButton(TEXT("Reset")).IsValid());
		if (const TSharedPtr<SPersonalUIButton> B = Page->GetButton(TEXT("Defaults")))
		{
			Built = Page->GetBuildCount();
			Scene.Click(Middle(RectOf(B)));
			Page->Tick(Page->GetCachedGeometry(), 0.0, .016f);
			TestEqual(At + TEXT("UI fixes: Defaults builds nothing"), Page->GetBuildCount(), Built);
			Kept(TEXT("the button Defaults"), Page->GetBuildCount() != Built);
		}
		// Keybinds: the set changed (the page updates in place).
		if (Run.Page == EPersonalUISettingsPage::Keybinds)
		{
			Built = Page->GetBuildCount();
			PersonalUIKeybinds::FKeySet Set = PersonalUIKeybinds::DefaultSet();
			PersonalUIKeybinds::SetDraftForTests(Set);
			Page->Tick(Page->GetCachedGeometry(), 0.0, .016f);
			TestEqual(At + TEXT("UI fixes: a change of the set builds nothing"), Page->GetBuildCount(), Built);
			Kept(TEXT("the set changed"), Page->GetBuildCount() != Built);
		}
		// A display change kept or reverted (RebuildNow).
		Page->RebuildNow();
		Kept(TEXT("built again at once (a display change kept)"), true);
	}
	return true;
}

// 2. Main Window Opacity (run 2, 2026-11-29): the ground (its color, the stone and grain, the body's clouding, its even black at 45%
// and the fade, which now starts at the window's inner top) runs under the tab rows too, and the opacity multiplies every layer of it
// the same way from top to bottom. At 100%, 50% and 20%, at every step, a pixel lets through the share the layers give there: behind
// the selected page tab (the ground as it is there), behind an unselected one (the ground and 35% black), in the band beside the tabs,
// under the selected tab where the row's line would be (no line, no black), and in the body. In the section row (under the frame's
// inner shadow) the selected tab matches the band beside it and an unselected one the band with its 35%. The tabs' frames, the
// labels, the line under an unselected tab, Pin, Close and the window frame stay solid. Not pinned, pinned with Quick-show held and
// pinned (the rows hidden, the body as the layers give it from 100% at its top).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsMainWindowOpacityTest, "ACE.Personal.UI.Settings.MainWindowOpacity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsMainWindowOpacityTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsFixesTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FLookFile Look;
	FDeskFixture Fixture(TEXT("SettingsFixesOpacity.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIBackpack::SetEmptyPagesForTests(true);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetEmptyPagesForTests(false); PersonalUIFadePieces::ResetForTests(); };
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	// The control: a black fill at 20% lets 0.8 through; the blending is the gamma-space one the layer model assumes.
	const float Control = ControlThrough(.2f);
	AddInfo(FString::Printf(TEXT("a black fill at 20%% lets %.3f of the scene through"), Control));
	TestTrue(TEXT("the blending multiplies shares (a black fill at 20% lets 0.8 through)"), FMath::Abs(Control - .8f) <= .01f);
	const float Tolerance = .03f, Solid = .05f;
	// A tile's alpha at a pixel, from the theme's own picture (the ground's model needs the stone's, the grain's and the cloud's).
	TMap<FString, TPair<FIntPoint, TArray<uint8>>> Tiles;
	auto TileAlpha = [&Tiles](const TCHAR* Name, int32 Step, int32 X, int32 Y) -> float
	{
		// Plan 48: the tile as drawn at the step (the matching made step's between them).
		const FString Path = FPersonalUIStyle::DataDir() / FString::Printf(TEXT("Textures/%d/%s.png"), FPersonalUIStyle::Get().SetAt(Name, Step), Name);
		TPair<FIntPoint, TArray<uint8>>* T = Tiles.Find(Path);
		if (!T)
		{
			T = &Tiles.Add(Path);
			TArray<uint8> Bytes;
			IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
			const TSharedPtr<IImageWrapper> Png = Module.CreateImageWrapper(EImageFormat::PNG);
			TArray64<uint8> Raw;
			if (FFileHelper::LoadFileToArray(Bytes, *Path) && Png && Png->SetCompressed(Bytes.GetData(), Bytes.Num()) && Png->GetRaw(ERGBFormat::BGRA, 8, Raw))
			{
				T->Key = FIntPoint(int32(Png->GetWidth()), int32(Png->GetHeight()));
				for (int64 I = 3; I < Raw.Num(); I += 4)
				{
					T->Value.Add(Raw[I]);
				}
			}
		}
		if (T->Key.X <= 0 || T->Key.Y <= 0)
		{
			return 0.f;
		}
		const int32 TX = ((X % T->Key.X) + T->Key.X) % T->Key.X, TY = ((Y % T->Key.Y) + T->Key.Y) % T->Key.Y;
		return T->Value[TY * T->Key.X + TX] / 255.f;
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::CloseAll();
		for (int32 N = 1; N <= 6; ++N)
		{
			PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
		}
		D.Options = FPersonalUIDeskOptions();
		const FIntPoint Screen(PersonalUISizes::CssPx(1200.f, Step), PersonalUISizes::CssPx(900.f, Step));
		D.SetScreen(Screen, Step);
		// Settings, Game Play: its body is empty left of the middle below the six buttons.
		const int32 SettingsSection = PersonalUIMenu::FindSection(TEXT("Settings"));
		const FString Id = PersonalUIMenu::OpenNew(SettingsSection, 0, FString(), TEXT("test"));
		D.MoveTo(Id, FIntPoint(PersonalUISizes::CssPx(40.f, Step), PersonalUISizes::CssPx(40.f, Step)));
		auto Desk = [] { return TSharedRef<SWidget>(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]); };
		const int32 FrameW = FMath::CeilToInt(4.f * Step / 100.f);
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			// 0: not pinned; 1: pinned with Quick-show held (the rows show); 2: pinned (the rows hidden).
			PersonalUIMenu::SetPinned(Id, Pass > 0);
			D.Options.bQuickShow = Pass == 1;
			const TCHAR* PassName = Pass == 0 ? TEXT("NotPinned") : Pass == 1 ? TEXT("PinnedQuickShow") : TEXT("Pinned");
			const TSharedPtr<SPersonalUIMenuWindow> Window = PersonalUIMenu::FindWidget(Id);
			if (!TestTrue(FString::Printf(TEXT("%d%%, %s: the window"), Step, PassName), Window.IsValid()))
			{
				continue;
			}
			// The window's geometry, in pixels on the screen.
			PersonalUIInterfaceLook::SetOpacity(EOpacity::MainWindow, 100);
			const FPair Full = RenderPair(Desk, Screen);
			const FIntRect Whole = D.Rect(Id);
			const int32 F = D.FramePx(Id);
			const int32 SectionRow = PersonalUIMenu::SectionRowPx(Step), PageRow = PersonalUIMenu::PageRowPx(Step);
			const int32 RowsTop = Whole.Min.Y + F, BodyTop = RowsTop + SectionRow + PageRow;
			const int32 BodyH = Whole.Max.Y - F - BodyTop;
			const TSharedPtr<SPersonalUITabs> Sections = Window->GetSectionTabs();
			const TSharedPtr<SPersonalUITabs> Pages = Window->GetPageTabs();
			const FIntRect PageRowRect = RectOf(Pages);
			auto FadeAt = [&](int32 Y)
			{
				// The fade over the rows (100% to 94.4% over the section row, 94.4% to 90% over the page row), then the body's from 90%.
				if (Pass < 2 && Y < RowsTop + SectionRow)
				{
					return FMath::Lerp(SPersonalUIWindow::RowFadeTop, SPersonalUIWindow::RowFadeMid, float(Y - RowsTop) / SectionRow);
				}
				if (Pass < 2 && Y < BodyTop)
				{
					return FMath::Lerp(SPersonalUIWindow::RowFadeMid, SPersonalUIWindow::RowFadeFoot, float(Y - RowsTop - SectionRow) / PageRow);
				}
				const TArray<TPair<float, float>> Stops = SPersonalUIWindow::BodyFade(BodyH, Step, Pass < 2 ? SPersonalUIWindow::RowFadeFoot : SPersonalUIWindow::RowFadeTop);
				const float BY = float(Y - BodyTop) + .5f;
				for (int32 I = 1; I < Stops.Num(); ++I)
				{
					if (BY <= Stops[I].Key)
					{
						const float Span = Stops[I].Key - Stops[I - 1].Key;
						return Span <= 0.f ? Stops[I].Value : FMath::Lerp(Stops[I - 1].Value, Stops[I].Value, (BY - Stops[I - 1].Key) / Span);
					}
				}
				return Stops.Last().Value;
			};
			// The share the ground's layers let through at a pixel, at an opacity: each layer's alpha times the opacity.
			auto Model = [&](FIntPoint P, float A, bool bTint)
			{
				const int32 X = P.X - Whole.Min.X - F, Y = P.Y - Whole.Min.Y - F;
				const bool bBody = P.Y >= BodyTop;
				float Share = 1.f - A;
				Share *= 1.f - TileAlpha(TEXT("tile_stone"), Step, X, Y) * A;
				Share *= 1.f - TileAlpha(TEXT("tile_grain"), Step, X, Y) * A;
				if (bBody)
				{
					Share *= 1.f - TileAlpha(TEXT("tile_cloud"), Step, X, P.Y - BodyTop) * A;
					Share *= 1.f - SPersonalUIWindow::BodyBlack * A;
				}
				Share *= 1.f - FadeAt(P.Y) * A;
				if (bTint)
				{
					Share *= 1.f - SPersonalUITab::UnselectedTint * A;
				}
				return Share;
			};
			for (const int32 Percent : {100, 50, 20})
			{
				const float A = Percent / 100.f;
				PersonalUIInterfaceLook::SetOpacity(EOpacity::MainWindow, Percent);
				const FPair Low = Percent == 100 ? Full : RenderPair(Desk, Screen);
				const FString Where = FString::Printf(TEXT("%d%%, %s, at %d%%: "), Step, PassName, Percent);
				SavePng(FString::Printf(TEXT("MainWindow_%d_%s_%d_OverWhite"), Step, PassName, Percent), Low.OverWhite);
				SavePng(FString::Printf(TEXT("MainWindow_%d_%s_%d_OverBlack"), Step, PassName, Percent), Low.OverBlack);
				auto Expect = [&](const FString& What, FIntPoint P, float Want, float Within)
				{
					const float Got = Low.Through(P);
					const FColor B = Low.OverBlack.At(P.X, P.Y), Wt = Low.OverWhite.At(P.X, P.Y);
					TestTrue(FString::Printf(TEXT("%s%s at (%d,%d): %.3f (over black %d,%d,%d; over white %d,%d,%d), wanted %.3f within %.2f"), *Where, *What, P.X, P.Y, Got,
						B.R, B.G, B.B, Wt.R, Wt.G, Wt.B, Want, Within), FMath::Abs(Got - Want) <= Within);
					return Got;
				};
				// The body: left of the middle, below Game Play's buttons.
				const FIntPoint BodyPoint(Whole.Min.X + F + PersonalUISizes::CssPx(150.f, Step), BodyTop + PersonalUISizes::CssPx(330.f, Step));
				Expect(TEXT("the body"), BodyPoint, Model(BodyPoint, A, false), Tolerance);
				if (Pass == 2)
				{
					TestTrue(Where + TEXT("pinned: above the pinned box nothing is drawn"), Low.Through(FIntPoint(Whole.Min.X + Whole.Width() / 2, Whole.Min.Y + 2)) > .97f);
					continue;
				}
				if (!TestTrue(Where + TEXT("both tab rows"), Sections && Pages && Sections->GetTabs().Num() == 7 && Pages->GetTabs().Num() == 5))
				{
					continue;
				}
				// The page row (below the frame's inner shadow): the selected Game Play, the unselected Character, the band right of the tabs.
				const FIntRect Selected = RectOf(Pages->GetTabs()[0]), Other = RectOf(Pages->GetTabs()[1]), LastPage = RectOf(Pages->GetTabs().Last());
				// Its right side: its left side lies in the frame's inner shadow (about 45 css px from the window's edge).
				const FIntPoint SelectedFace(Selected.Max.X - FrameW - PersonalUISizes::CssPx(3.f, Step), Middle(Selected).Y);
				const FIntPoint OtherFace(Other.Min.X + FrameW + PersonalUISizes::CssPx(3.f, Step), Middle(Other).Y);
				const FIntPoint Band((LastPage.Max.X + PageRowRect.Max.X) / 2, Middle(LastPage).Y);
				Expect(TEXT("behind the selected page tab Game Play (the ground)"), SelectedFace, Model(SelectedFace, A, false), Tolerance);
				Expect(TEXT("behind the page tab Character (the ground and 35%)"), OtherFace, Model(OtherFace, A, true), Tolerance);
				Expect(TEXT("the band right of the page tabs"), Band, Model(Band, A, false), Tolerance);
				// Under the selected tab, where the row's line runs: the ground, no line and no black.
				const FIntPoint Foot(Middle(Selected).X, PageRowRect.Max.Y - 1);
				Expect(TEXT("under the selected tab (no line)"), Foot, Model(Foot, A, false), Tolerance);
				const FColor FootColor = Low.OverBlack.At(Foot.X, Foot.Y), Above = Low.OverBlack.At(Foot.X, Foot.Y - PersonalUISizes::CssPx(6.f, Step));
				TestTrue(FString::Printf(TEXT("%sunder the selected tab the same as its face above (%d,%d,%d and %d,%d,%d over black): no line, no black foot"), *Where,
					FootColor.R, FootColor.G, FootColor.B, Above.R, Above.G, Above.B), FMath::Abs(int32(FootColor.R) - Above.R) <= 8 && FMath::Abs(int32(FootColor.G) - Above.G) <= 8);
				// The section row, in the frame's inner shadow: the selected Settings as the band beside it, Character as the band with 35%.
				const FIntRect SettingsTab = RectOf(Sections->GetTabs()[6]), CharacterTab = RectOf(Sections->GetTabs()[3]), Pin = RectOf(Window->GetPinButton());
				const int32 SY = Middle(SettingsTab).Y;
				const FIntPoint SectionBand((SettingsTab.Max.X + Pin.Min.X) / 2, SY);
				const float BandThrough = Low.Through(SectionBand);
				const float BandModel = Model(SectionBand, A, false);
				const float Shadow = BandModel > .01f ? BandThrough / BandModel : 1.f;
				const FIntPoint SettingsFace(SettingsTab.Min.X + FrameW + PersonalUISizes::CssPx(3.f, Step), SY);
				const FIntPoint CharacterFace(CharacterTab.Min.X + FrameW + PersonalUISizes::CssPx(3.f, Step), SY);
				Expect(TEXT("behind the selected section tab Settings (the band beside it, the frame's shadow over both)"), SettingsFace, Model(SettingsFace, A, false) * Shadow, Tolerance);
				Expect(TEXT("behind the section tab Character (the band with 35%)"), CharacterFace, Model(CharacterFace, A, true) * Shadow, Tolerance);
				// Solid at every opacity.
				for (const TPair<FString, FIntRect>& T : {TPair<FString, FIntRect>(TEXT("page tab Character"), Other), TPair<FString, FIntRect>(TEXT("selected page tab Game Play"), Selected),
					TPair<FString, FIntRect>(TEXT("section tab Character"), CharacterTab)})
				{
					Expect(T.Key + TEXT(": its frame (left)"), FIntPoint(T.Value.Min.X + 1, Middle(T.Value).Y), 0.f, Solid);
					const FIntRect R = T.Value;
					const float Label = Low.LeastThrough(FIntRect(R.Min.X + R.Width() / 4, R.Min.Y + R.Height() / 4, R.Max.X - R.Width() / 4, R.Max.Y - R.Height() / 4));
					TestTrue(FString::Printf(TEXT("%s%s: its label solid (%.3f)"), *Where, *T.Key, Label), Label <= Solid);
				}
				const int32 Line = PersonalUISizes::Px(PersonalUISizes::ESize::TabLine, Step);
				const float LineThrough = Low.LeastThrough(FIntRect(Middle(Other).X - 2, PageRowRect.Max.Y - Line, Middle(Other).X + 2, PageRowRect.Max.Y));
				TestTrue(FString::Printf(TEXT("%sthe page row's line under Character solid (%.3f)"), *Where, LineThrough), LineThrough <= Solid);
				Expect(TEXT("Pin"), Middle(Pin), 0.f, Solid);
				Expect(TEXT("Close"), Middle(RectOf(Window->GetCloseButton())), 0.f, Solid);
				Expect(TEXT("the window frame"), FIntPoint(Whole.Min.X + D.FramePx(Id) / 2, Middle(Whole).Y), 0.f, Solid);
				if (Step == 100 && Pass == 0)
				{
					AddInfo(FString::Printf(TEXT("%sshares: selected page tab %.3f, page tab %.3f, band %.3f, under the selected tab %.3f, body %.3f, section band %.3f (frame shadow %.2f)"),
						*Where, Low.Through(SelectedFace), Low.Through(OtherFace), Low.Through(Band), Low.Through(Foot), Low.Through(BodyPoint), BandThrough, Shadow));
				}
			}
		}
		PersonalUIMenu::Close(Id, TEXT("test"));
		PersonalUIWindows::Forget(Id);
	}
	PersonalUIInterfaceLook::SetOpacity(EOpacity::MainWindow, 100);
	return true;
}

// 3. Target Bar Opacity. 2026-11-30 (gvbz, audit): the setting is removed; the target window is always drawn at 100%: with 50 or 20
// saved (from before) the black middle, the stance picture and the bag stay solid, as the two gold lines, a gem and the frame.
// (Run 2, 2026-11-29, had the whole ground picture fade with the setting.)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsTargetBarOpacityTest, "ACE.Personal.UI.Settings.TargetBarOpacity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsTargetBarOpacityTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsFixesTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FLookFile Look;
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUITargetToolbar::FEnv Env;
	Env.CombatMode = [] { return int32(ACECombatMode::NonCombat); };
	Env.Ammo = [] { return 0; };
	Env.IsPackOpen = [] { return false; };
	Env.IsSectionOpen = [](int32) { return false; };
	Env.IsGemEnabled = [](int32) { return true; };
	Env.IsDragOverPack = [] { return false; };
	PersonalUITargetToolbar::SetEnvForTests(&Env);
	PersonalUITargetBar::SetSelectionForTests(FPersonalUITargetSelection());
	ON_SCOPE_EXIT
	{
		PersonalUITargetToolbar::SetEnvForTests(nullptr);
		PersonalUITargetBar::SetSelectionForTests(TOptional<FPersonalUITargetSelection>());
		PersonalUIScale::SetTestStep(0);
		PersonalUIInterfaceLook::SetOpacity(EOpacity::TargetBar, 100);
	};
	const float Tolerance = .04f, Solid = .05f;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		const PersonalUITargetToolbar::FLayoutPx L = PersonalUITargetToolbar::Layout(Step);
		auto C = [Step](float Css) { return PersonalUISizes::CssPx(Css, Step); };
		const int32 M = C(24.f);
		const FIntPoint Screen = L.Size + FIntPoint(2 * M, 2 * M);
		auto Make = [&L, M]
		{
			return TSharedRef<SWidget>(SNew(SPersonalUIScaler)
				[
					SNew(SBox).Padding(PersonalUIScale::Units(M), PersonalUIScale::Units(M), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)
					[
						SNew(SBox).WidthOverride(PersonalUIScale::Units(L.Size.X)).HeightOverride(PersonalUIScale::Units(L.Size.Y))
						[
							SNew(SPersonalUITargetToolbar)
						]
					]
				]);
		};
		const int32 F = L.Frame;
		auto At = [&](float X, float Y) { return FIntPoint(M + F + C(X), M + F + C(Y)); };
		PersonalUIInterfaceLook::SetOpacity(EOpacity::TargetBar, 100);
		const FPair Full = RenderPair(Make, Screen);
		TestTrue(FString::Printf(TEXT("%d%%: at 100%% the middle, the stance picture and the bag are solid"), Step), Full.Through(At(160.f, 45.f)) <= Solid
			&& Full.Through(At(32.f, 34.f)) <= Solid && Full.Through(At(300.f, 40.f)) <= Solid);
		for (const int32 Percent : {50, 20})
		{
			PersonalUIInterfaceLook::SetOpacity(EOpacity::TargetBar, Percent);
			const FPair Low = RenderPair(Make, Screen);
			TestEqual(FString::Printf(TEXT("%d%%, %d%% saved: the value in effect is 100"), Step, Percent), PersonalUIInterfaceLook::GetOpacity(EOpacity::TargetBar), 100);
			// Solid whatever is saved.
			const float Control = 0.f;
			auto Expect = [&](const TCHAR* What, FIntPoint P, float Want, float Within)
			{
				const float Got = Low.Through(P);
				TestTrue(FString::Printf(TEXT("%d%%, at %d%%: %s at (%d,%d): %.3f, wanted %.2f within %.2f"), Step, Percent, What, P.X, P.Y, Got, Want, Within), FMath::Abs(Got - Want) <= Within);
			};
			// The ground picture (no target: no name and no meter there): the middle, the stance picture, the bag.
			Expect(TEXT("the middle under the gems"), At(160.f, 45.f), Control, Solid);
			Expect(TEXT("the middle by the meter's place"), At(200.f, 58.f), Control, Solid);
			Expect(TEXT("the stance picture"), At(32.f, 34.f), Control, Solid);
			Expect(TEXT("the bag"), At(300.f, 40.f), Control, Solid);
			// Solid: the two gold lines, a gem, the frame.
			Expect(TEXT("the top gold line"), At(170.f, 2.f), 0.f, Solid);
			Expect(TEXT("the bottom gold line"), At(170.f, 66.f), 0.f, Solid);
			Expect(TEXT("the first gem"), FIntPoint(M, M) + Middle(L.Gems[0]), 0.f, Solid);
			Expect(TEXT("the frame"), FIntPoint(M + F / 2, M + L.Size.Y / 2), 0.f, Solid);
			if (Step == 100)
			{
				SavePng(FString::Printf(TEXT("TargetBar_%d_%d_OverWhite"), Step, Percent), Low.OverWhite);
			}
		}
	}
	return true;
}

// 4. The six Game Play buttons: a click sent through the page (as the player's) reaches retail's own action while retail's options
// panel is closed, as it always is with the new interface. Help, Keyboard Layout and Leave World run retail's handler and show its
// effect (his client help window since his v168, the Keybinds page in place of retail's keyboard window (run 2), the leaving line); Quit, Plugin Manager and Reset Graphics would quit the editor, need a
// game instance's plugin subsystem, or reset the editor's display, so their call is recorded at the same point instead.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsGamePlayClicksTest, "ACE.Personal.UI.Settings.GamePlayClicks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsGamePlayClicksTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsFixesTests;
	FDeskFixture Fixture(TEXT("SettingsFixesClicks.json"));
	PersonalUIScale::SetTestStep(100);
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
	TArray<FString> Recorded;
	FPersonalNewInterface::SetRetailOptionStubForTests([&Recorded, Manager](UACEUIGameplayBinder* B, const FString& Name)
	{
		if (Name != TEXT("GameplayOptions_Quit_Button") && Name != TEXT("GameplayOptions_Plugins_Button") && Name != TEXT("GameplayOptions_ResetGraphics_Button"))
		{
			return false;
		}
		const TSharedPtr<FACEUIElement> Panel = Manager->FindElementByName(TEXT("OptionsPanel_Field"));
		Recorded.Add(FString::Printf(TEXT("%s (retail's handler takes it: %s; its panel %s)"), *Name, FPersonalNewInterface::IsRetailOptionsPageOpenForTests(B) ? TEXT("yes") : TEXT("no"),
			Panel && Panel->bVisible ? TEXT("shown") : TEXT("closed")));
		return true;
	});
	PersonalUISettings::FEnv Env;
	Env.ClickRetail = [Binder](const FString& Name) { return FPersonalNewInterface::ClickRetailOption(Binder, Name); };
	PersonalUISettings::SetEnvForTests(&Env);
	ON_SCOPE_EXIT
	{
		FPersonalNewInterface::SetRetailOptionStubForTests(nullptr);
		PersonalUISettings::SetEnvForTests(nullptr);
		ACEInputBindings::Cancel();
		Binder->Shutdown();
		Canvas->SetGameplayBinder(nullptr);
		Manager->Shutdown();
		Dat->Deinitialize();
	};
	auto Visible = [Manager](const TCHAR* Name)
	{
		const TSharedPtr<FACEUIElement> Element = Manager->FindElementByName(Name);
		return Element.IsValid() && Element->bVisible;
	};
	auto KeyboardShown = [&] { return Visible(TEXT("RootGameplay_Keyboard_Field")) || Visible(TEXT("RootKeyboard_Field")); };
	FPersonalNewInterface::SetActive(true);
	TestFalse(TEXT("retail's options panel is closed, as in play"), Visible(TEXT("OptionsPanel_Field")));
	TestFalse(TEXT("retail's handler would not take its Game Play buttons now (the cause)"), FPersonalNewInterface::IsRetailOptionsPageOpenForTests(Binder));

	const int32 Section = PersonalUIMenu::FindSection(TEXT("Settings"));
	const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::GamePlay);
	FHitScene Scene(SNew(SPersonalUIScaler)[Page], FPersonalUIPageArea::SectionBodyPx(Section, 100));
	auto ClickButton = [&](const TCHAR* Label)
	{
		const TSharedPtr<SWidget> Took = Scene.Click(Middle(PlacedRect(Page, TEXT("button ") + FString(Label))));
		TestTrue(FString(Label) + TEXT(": the click is the button's"), Took.IsValid() && Took == Page->GetButton(Label));
		TestFalse(FString(Label) + TEXT(": retail's options panel stays closed"), Visible(TEXT("OptionsPanel_Field")));
		TestFalse(FString(Label) + TEXT(": retail's open page is put back"), FPersonalNewInterface::IsRetailOptionsPageOpenForTests(Binder));
	};

	// Run 2 (2026-11-29): retail's handler runs, and its ToggleKeyboardMappingUI (the one marked line) opens the Settings section's
	// Keybinds page instead of retail's keyboard window; the page's lock is on while it is shown. A second click closes it.
	TestFalse(TEXT("Keyboard Layout: closed before"), KeyboardShown());
	// Package check (2026-12-12): the button is gone; the keyboard settings action goes the same way.
	TestFalse(TEXT("Game Play has no Keyboard Layout button"), Page->GetButton(TEXT("Keyboard Layout")).IsValid());
	Binder->ToggleKeyboardMappingUI();
	TestFalse(TEXT("Keyboard Layout: retail's keyboard window stays closed"), KeyboardShown());
	const FString Keybinds = PersonalUIMenu::FindShowing(Section, int32(EPersonalUISettingsPage::Keybinds));
	TestFalse(TEXT("Keyboard Layout: a main menu window shows Settings, Keybinds"), Keybinds.IsEmpty());
	TestTrue(TEXT("Keyboard Layout: the Keybinds lock is on (game keys off)"), PersonalUIKeybinds::IsLocked() && ACEInputBindings::IsEditing());
	// Retail's refresh (every tick in play) ends the edit mode while its own keyboard window is closed; not the page's lock.
	FPersonalNewInterface::RefreshRetailKeyboardForTests(Binder);
	FPersonalNewInterface::RefreshRetailKeyboardForTests(Binder);
	TestTrue(TEXT("Keyboard Layout: the lock holds through retail's keyboard refresh"), ACEInputBindings::IsEditing());
	Binder->ToggleKeyboardMappingUI();
	TestTrue(TEXT("Keyboard Layout again: the window on Keybinds closes"), PersonalUIMenu::FindShowing(Section, int32(EPersonalUISettingsPage::Keybinds)).IsEmpty());
	TestFalse(TEXT("Keyboard Layout again: retail's keyboard window still closed"), KeyboardShown());
	TestFalse(TEXT("Keyboard Layout again: the lock is off"), PersonalUIKeybinds::IsLocked() || ACEInputBindings::IsEditing());
	ClickButton(TEXT("Plugin Manager"));
	ClickButton(TEXT("Reset Graphics"));
	ClickButton(TEXT("Leave World"));
	TestEqual(TEXT("Leave World: retail's leaving line shows"), FPersonalNewInterface::RetailNoticeForTests(Binder), FString(TEXT("Returning to character selection...")));
	ClickButton(TEXT("Quit"));
	TestEqual(TEXT("Plugin Manager, Reset Graphics and Quit reach retail's handler with its panel taken as open and still closed"), FString::Join(Recorded, TEXT(", ")),
		FString(TEXT("GameplayOptions_Plugins_Button (retail's handler takes it: yes; its panel closed), ")
			TEXT("GameplayOptions_ResetGraphics_Button (retail's handler takes it: yes; its panel closed), ")
			TEXT("GameplayOptions_Quit_Button (retail's handler takes it: yes; its panel closed)")));
	// Interface v179 fixes (gvbz, 2026-12-10): Help opens his client help window (OpenClientHelp). A game instance with a viewport and a
	// player controller, as his KeyboardUtilityWindows test, and stand-ins of the new interface's two layers at their viewport orders.
	// Last in the test: the game instance's own new interface subsystem turns the interface off when it shuts down.
	{
		auto* HelpGI = NewObject<UGameInstance>(GEngine);
		HelpGI->InitializeStandalone();
		UWorld* HelpWorld = HelpGI->GetWorld();
		auto* Viewport = NewObject<UGameViewportClient>(GEngine);
		HelpGI->GetWorldContext()->GameViewport = Viewport;
		const TSharedRef<SOverlay> Overlay = SNew(SOverlay);
		Viewport->SetViewportOverlayWidget(nullptr, Overlay);
		auto* PC = HelpWorld->SpawnActor<AACEPlayerController>();
		const TSharedRef<SWidget> WindowsLayer = SNew(SBox), ModalLayer = SNew(SBox);
		Viewport->AddViewportWidgetContent(WindowsLayer, PersonalUILayerOrder::BackZOrder);
		Viewport->AddViewportWidgetContent(ModalLayer, PersonalUILayerOrder::ModalZOrder);
		FPersonalNewInterface::SetPlayerControllerForTests(Binder, PC);
		ON_SCOPE_EXIT
		{
			FPersonalNewInterface::SetPlayerControllerForTests(Binder, nullptr);
			PC->CloseClientHelp();
			HelpGI->Shutdown();
			GEngine->DestroyWorldContext(HelpWorld);
			HelpWorld->DestroyWorld(false);
		};
		auto IndexOf = [&Overlay](TFunctionRef<bool(const TSharedRef<SWidget>&)> Is)
		{
			FChildren* Children = Overlay->GetChildren();
			for (int32 I = 0; I < Children->Num(); ++I)
			{
				if (Is(Children->GetChildAt(I)))
				{
					return I;
				}
			}
			return int32(INDEX_NONE);
		};
		auto HelpIndex = [&] { return IndexOf([](const TSharedRef<SWidget>& W) { return W->GetType() == FName(TEXT("SACERetailHelp")); }); };
		ClickButton(TEXT("Help"));
		const int32 Help = HelpIndex();
		const int32 Windows = IndexOf([&](const TSharedRef<SWidget>& W) { return W == WindowsLayer; });
		const int32 Modal = IndexOf([&](const TSharedRef<SWidget>& W) { return W == ModalLayer; });
		TestTrue(TEXT("Help: his client help window opens in the viewport"), Help != INDEX_NONE);
		TestTrue(FString::Printf(TEXT("Help: above the new interface's windows (order 1610 over 1499), under its question windows (5000) (%d, %d, %d)"), Windows, Help, Modal),
			Windows != INDEX_NONE && Windows < Help && Help < Modal);
		// Escape with a window of the new interface open under it: the help window closes first, as on his client; the next one closes the window.
		const FString Under = PersonalUIMenu::OpenNew(Section, int32(EPersonalUISettingsPage::GamePlay), FString(), TEXT("test"));
		TestTrue(TEXT("Escape: a Settings window is open under the help window"), PersonalUIMenu::IsOpen(Under));
		TestTrue(TEXT("Escape is taken"), FPersonalNewInterface::HandleEscapeFor(PC, false));
		TestTrue(TEXT("Escape closes his help window first"), HelpIndex() == INDEX_NONE);
		TestTrue(TEXT("and the Settings window under it stays open"), PersonalUIMenu::IsOpen(Under));
		TestTrue(TEXT("the next Escape closes the Settings window"), FPersonalNewInterface::HandleEscapeFor(PC, false) && !PersonalUIMenu::IsOpen(Under));
		TestFalse(TEXT("with nothing open, Escape goes on to his handler"), FPersonalNewInterface::HandleEscapeFor(PC, false));
	}
	return true;
}
// UI fixes (2026-12-08, step 6): the Settings pages Character, Chat, Config and Keybinds take effect at once. Through the widgets: a
// Character check box sends its option, a Chat check box sets the window's groups, a Config check box and select set their option; no
// page is built again for any of them and the Config select is set in place. A slow slider (Far Terrain Radius) sets its option only
// when let go, its value text following the drag. Defaults asks on each page: Cancel changes nothing, Defaults sets at once. A Display
// change reverted (stand-in: the engine's values set back and the change's event) sets the select back. The settings file is written
// once a second after the last change, and at once when the page goes (its window closed), at a logout and when the client quits.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsAtOnceTest, "ACE.Personal.UI.Fixes.SettingsAtOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsAtOnceTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsFixesTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FLookFile Look;
	PersonalUIScale::SetTestStep(100);
	// A fake client and chat windows.
	uint32 O1 = ACECharacterOptions::Options1Default, O2 = ACECharacterOptions::Options2Default;
	TArray<FString> Sent;
	TArray<uint64> Chat = {ACERetailChat::MainWindowDefault, ACERetailChat::FloatyDefaults[0], ACERetailChat::FloatyDefaults[1], ACERetailChat::FloatyDefaults[2],
		ACERetailChat::FloatyDefaults[3]};
	Look.Env.Options1 = [&O1] { return O1; };
	Look.Env.Options2 = [&O2] { return O2; };
	Look.Env.SendOption = [&](int32 Option, bool bOn)
	{
		const FACECharacterOptionDesc* D = ACECharacterOptions::Find(Option);
		uint32& W = D->bInOptions2 ? O2 : O1;
		W = bOn ? (W | D->Flag) : (W & ~D->Flag);
		Sent.Add(FString::Printf(TEXT("0x%02X %d"), Option, bOn ? 1 : 0));
	};
	Look.Env.ChatFilter = [&Chat](int32 W) { return Chat.IsValidIndex(W) ? Chat[W] : 0ull; };
	Look.Env.SetChatFilters = [&Chat](const TArray<uint64>& Masks) { Chat = Masks; };
	TArray<FString> Asked;
	FString Answer = TEXT("Cancel");
	Look.Env.Ask = [&Asked, &Answer](const FString& Text, const TArray<FString>& Buttons, TFunction<void(const FString&)> OnAnswer)
	{
		Asked.Add(Text + TEXT(" [") + FString::Join(Buttons, TEXT(", ")) + TEXT("]"));
		OnAnswer(Answer);
	};
	// The engine's settings: a stand-in (the live path goes through FACEDesktopDisplay::ApplyModeChange's Keep/Revert prompt).
	TMap<FString, float> Engine = {{TEXT("Display"), 2.f}, {TEXT("VSync"), 0.f}, {TEXT("GraphicsQuality"), 2.f}};
	TArray<FString> EngineDid;
	PersonalUISettingsConfig::FEnv ConfigEnv;
	ConfigEnv.EngineValue = [&Engine](const FString& K) { return Engine.FindRef(K); };
	ConfigEnv.EngineText = [](const FString& K) { return K == TEXT("Resolution") ? FString(TEXT("1280 × 720")) : K == TEXT("FrameLimit") ? FString(TEXT("Unlimited")) : FString(); };
	ConfigEnv.SetEngine = [&Engine, &EngineDid](const FString& K, float V, const FString& T) { Engine.Add(K, V); EngineDid.Add(K); };
	ConfigEnv.SendOption = [](int32, bool) {};
	ConfigEnv.ResetRetail = [] {};
	PersonalUISettingsConfig::SetEnvForTests(&ConfigEnv);
	double Clock = 5000.0;
	PersonalUISettingsSave::SetClockForTests([&Clock] { return Clock; });
	PersonalUISettingsSave::SaveNow(TEXT("test"));
	const float Radius0 = ACERuntimeOptions::Get(TEXT("PersonalFarTerrainRadius"));
	const float Glow0 = ACERuntimeOptions::Get(TEXT("ObjectGlow"));
	const float Master0 = ACERuntimeOptions::Get(TEXT("MasterVolume"));
	ON_SCOPE_EXIT
	{
		ACERuntimeOptions::Set(TEXT("PersonalFarTerrainRadius"), Radius0);
		ACERuntimeOptions::Set(TEXT("ObjectGlow"), Glow0);
		ACERuntimeOptions::Set(TEXT("MasterVolume"), Master0);
		PersonalUISettingsSave::SaveNow(TEXT("test"));
		PersonalUISettingsSave::SetClockForTests(nullptr);
		PersonalUISettingsConfig::SetEnvForTests(nullptr);
		PersonalUIScale::SetTestStep(0);
	};
	const FIntPoint Size = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Settings")), 100);
	// A check box clicked through the widget (its box at the left).
	const auto ClickCheck = [](FHitScene& Scene, const TSharedPtr<SPersonalUICheck>& C)
	{
		const FIntRect R = RectOf(C);
		Scene.Click(Middle(FIntRect(R.Min, R.Min + FIntPoint(20, R.Height()))));
	};
	// Defaults with Cancel, then with Defaults: asked each time, nothing built.
	const auto AskDefaults = [&](const FString& At, FHitScene& Scene, const TSharedRef<SPersonalUISettingsPage>& Page, TFunction<bool()> Unchanged)
	{
		const TSharedPtr<SPersonalUIButton> B = Page->GetButton(TEXT("Defaults"));
		if (!TestTrue(At + TEXT("Defaults"), B.IsValid()))
		{
			return;
		}
		const int32 Built = Page->GetBuildCount();
		Asked.Reset();
		Answer = TEXT("Cancel");
		Scene.Click(Middle(RectOf(B)));
		TestEqual(At + TEXT("Defaults asks, Defaults at the left and Cancel at the right"), Asked.Num() ? Asked[0] : FString(),
			FString(TEXT("Set every option on this page to its default? [Defaults, Cancel]")));
		TestTrue(At + TEXT("Cancel: nothing set"), Unchanged());
		Answer = TEXT("Defaults");
		Scene.Click(Middle(RectOf(B)));
		Page->Tick(Page->GetCachedGeometry(), 0.0, .016f);
		TestFalse(At + TEXT("Defaults: set at once"), Unchanged());
		TestEqual(At + TEXT("Defaults builds nothing"), Page->GetBuildCount(), Built);
	};

	// Character.
	{
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Character);
		FHitScene Scene(SNew(SPersonalUIScaler)[Page], Size);
		Scene.Paint();
		const int32 Built = Page->GetBuildCount();
		const FString Label = PersonalUISettings::CharacterRows()[1].Label;
		const int32 Option = PersonalUISettings::CharacterRows()[1].Option;
		const bool bWas = PersonalUISettings::IsOptionSet(Option);
		ClickCheck(Scene, Page->GetCheck(Label));
		TestEqual(TEXT("Character: the click sends its one option at once"), FString::Join(Sent, TEXT(", ")), FString::Printf(TEXT("0x%02X %d"), Option, bWas ? 0 : 1));
		TestEqual(TEXT("Character: the box shows it"), Page->GetCheck(Label)->IsChecked(), !bWas);
		TestEqual(TEXT("Character: nothing built"), Page->GetBuildCount(), Built);
		AskDefaults(TEXT("Character: "), Scene, Page, [&] { return PersonalUISettings::IsOptionSet(Option) == !bWas; });
	}
	// Chat.
	{
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Chat);
		FHitScene Scene(SNew(SPersonalUIScaler)[Page], Size);
		Scene.Paint();
		const int32 Built = Page->GetBuildCount();
		ClickCheck(Scene, Page->GetCheck(TEXT("1:4")));
		TestFalse(TEXT("Chat: window 1's Tells off at once"), PersonalUISettings::HasGroup(Chat[1], 4));
		TestEqual(TEXT("Chat: nothing built"), Page->GetBuildCount(), Built);
		AskDefaults(TEXT("Chat: "), Scene, Page, [&] { return !PersonalUISettings::HasGroup(Chat[1], 4); });
	}
	// Config.
	{
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
		FHitScene Scene(SNew(SPersonalUIScaler)[Page], Size);
		Scene.Paint();
		const int32 Built = Page->GetBuildCount();
		const auto ShowPlaced = [&](const FString& Name)
		{
			const FIntRect R = PlacedRect(Page, TEXT("content:") + Name);
			Page->GetScrollBox()->SetOffsetPx(FMath::Clamp(float(R.Min.Y - 40), 0.f, Page->GetScrollBox()->MaxOffsetPx()));
			Scene.Paint();
		};
		// A check box: Custom Object Highlighting.
		const FString Glow = PersonalUISettingsConfig::FindRow(TEXT("ObjectGlow"))->Label;
		ShowPlaced(TEXT("check ") + Glow);
		const bool bGlow = ACERuntimeOptions::Get(TEXT("ObjectGlow")) > .5f;
		ClickCheck(Scene, Page->GetCheck(Glow));
		TestEqual(TEXT("Config: a check box in effect at once"), ACERuntimeOptions::Get(TEXT("ObjectGlow")) > .5f, !bGlow);
		// A select: Display, Windowed to Borderless; then reverted (the stand-in of Revert): the select goes back.
		const FString Display = PersonalUISettingsConfig::FindRow(TEXT("Display"))->Label;
		ShowPlaced(TEXT("select ") + Display);
		const TSharedPtr<SPersonalUISelect> Select = Page->GetSelect(Display);
		if (TestTrue(TEXT("Config: the Display select"), Select.IsValid()))
		{
			const int32 Width0 = PlacedRect(Page, TEXT("content:select ") + Display).Width();
			Scene.Click(Middle(RectOf(Select)));
			Select->Pick(1);
			Page->Tick(Page->GetCachedGeometry(), 0.0, .016f);
			TestTrue(TEXT("Config: Display set at once"), EngineDid.Contains(TEXT("Display")) && Engine.FindRef(TEXT("Display")) == 1.f);
			const int32 Width1 = PlacedRect(Page, TEXT("content:select ") + Display).Width();
			TestTrue(FString::Printf(TEXT("Config: the select's box follows its text (%d to %d px)"), Width0, Width1), Width1 != Width0);
			TestTrue(TEXT("Config: the same select, set in place"), Page->GetSelect(Display) == Select);
			TestTrue(FString::Printf(TEXT("Config: the face as wide as its place (%d, %d)"), Select->GetWidthPx(), Width1), FMath::Abs(Select->GetWidthPx() - Width1) <= 1);
			Engine.Add(TEXT("Display"), 2.f);
			PersonalUISettingsConfig::NoteLiveChanged();
			Page->Tick(Page->GetCachedGeometry(), 0.0, .016f);
			TestEqual(TEXT("Config: reverted, the select back to Windowed"), Select->GetSelectedText(), FString(TEXT("Windowed")));
		}
		// The slow slider: Far Terrain Radius, set only when let go.
		const FString RadiusLabel = PersonalUISettingsConfig::FindRow(TEXT("PersonalFarTerrainRadius"))->Label;
		ShowPlaced(TEXT("slider track ") + RadiusLabel);
		const TSharedPtr<SPersonalUISlider> Slider = Page->GetSlider(RadiusLabel);
		const FIntRect Track = RectOf(Slider);
		if (TestTrue(TEXT("Config: Far Terrain Radius"), Slider.IsValid() && Track.Width() > 40))
		{
			const float Before = ACERuntimeOptions::Get(TEXT("PersonalFarTerrainRadius"));
			Scene.Press(FIntPoint(Track.Min.X + 10, Middle(Track).Y));
			bool bSetDuring = false, bTextFollows = true;
			for (int32 X = Track.Min.X + 10; X < Track.Max.X - 10; X += 11)
			{
				Scene.Move(FIntPoint(X, Middle(Track).Y));
				Page->Tick(Page->GetCachedGeometry(), 0.0, .016f);
				bSetDuring |= !FMath::IsNearlyEqual(ACERuntimeOptions::Get(TEXT("PersonalFarTerrainRadius")), Before);
				bTextFollows &= Page->GetSliderValueText(RadiusLabel) == PersonalUISettingsConfig::ValueText(*PersonalUISettingsConfig::FindRow(TEXT("PersonalFarTerrainRadius")), Slider->GetValue());
			}
			TestFalse(TEXT("Config: Far Terrain Radius not set during the drag"), bSetDuring);
			TestTrue(TEXT("Config: its value text follows the drag"), bTextFollows);
			Scene.Release(FIntPoint(Track.Max.X - 10, Middle(Track).Y));
			TestEqual(TEXT("Config: set when let go"), ACERuntimeOptions::Get(TEXT("PersonalFarTerrainRadius")), Slider->GetValue());
		}
		TestEqual(TEXT("Config: nothing built for a check box, a select and a slider"), Page->GetBuildCount(), Built);
		PersonalUISettingsConfig::SetValue(TEXT("MasterVolume"), .3f);
		AskDefaults(TEXT("Config: "), Scene, Page, [] { return FMath::IsNearlyEqual(ACERuntimeOptions::Get(TEXT("MasterVolume")), .3f, 1e-3f); });
		TestEqual(TEXT("Config: Defaults sets the slider in place"), Page->GetSlider(PersonalUISettingsConfig::FindRow(TEXT("MasterVolume"))->Label)->GetValue(), 1.f);
		// The delayed save: written once, a second after the last change.
		PersonalUISettingsSave::SaveNow(TEXT("test"));
		const int32 Writes = PersonalUISettingsSave::Writes();
		PersonalUISettingsConfig::SetValue(TEXT("ObjectGlow"), 1.f);
		Clock += .6;
		PersonalUISettingsSave::Tick();
		PersonalUISettingsConfig::SetValue(TEXT("ObjectGlow"), 0.f);
		Clock += .6;
		PersonalUISettingsSave::Tick();
		TestEqual(TEXT("save: not written within a second of the last change"), PersonalUISettingsSave::Writes(), Writes);
		Clock += .5;
		PersonalUISettingsSave::Tick();
		TestEqual(TEXT("save: written once a second after the last change"), PersonalUISettingsSave::Writes(), Writes + 1);
		// The page going (its window closed): a waiting change written at once.
		PersonalUISettingsConfig::SetValue(TEXT("ObjectGlow"), 1.f);
		TestTrue(TEXT("save: a change waits"), PersonalUISettingsSave::IsPending());
		Scene.Handler.Reset();
		Scene.Window->SetContent(SNullWidget::NullWidget);
	}
	TestFalse(TEXT("save: the window closed, written at once"), PersonalUISettingsSave::IsPending());
	// A logout and the quit.
	int32 Writes = PersonalUISettingsSave::Writes();
	PersonalUISettingsSave::NoteWorld(true);
	PersonalUISettingsConfig::SetValue(TEXT("ObjectGlow"), 0.f);
	PersonalUISettingsSave::NoteWorld(false);
	TestEqual(TEXT("save: a logout writes at once"), PersonalUISettingsSave::Writes(), Writes + 1);
	PersonalUISettingsConfig::SetValue(TEXT("ObjectGlow"), 1.f);
	TestTrue(TEXT("save: the quit is heard"), PersonalUISettingsSave::IsQuitHooked());
	PersonalUISettingsSave::SaveAtQuit();
	TestEqual(TEXT("save: the quit writes at once"), PersonalUISettingsSave::Writes(), Writes + 2);
	TestFalse(TEXT("save: nothing waits"), PersonalUISettingsSave::IsPending());
	return true;
}

// UI fixes (2026-12-08, step 8): pictures at 100% (Saved/Automation/PersonalUISettingsFixes/Fixes/100): the Keybinds page with a
// selected row, the four Settings pages without Apply and Reset, and the Defaults question (Defaults at the left, Cancel at the right).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFixesPicturesTest, "ACE.Personal.UI.Fixes.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFixesPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsFixesTests;
	if (GUsingNullRHI || !FApp::CanEverRender() || !FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FLookFile Look;
	PersonalUIScale::SetTestStep(100);
	PersonalUISettingsConfig::FEnv ConfigEnv;
	ConfigEnv.EngineValue = [](const FString& K) { return K == TEXT("Display") ? 2.f : K == TEXT("GraphicsQuality") ? 2.f : 0.f; };
	ConfigEnv.EngineText = [](const FString& K) { return K == TEXT("Resolution") ? FString(TEXT("1920 × 1080")) : K == TEXT("FrameLimit") ? FString(TEXT("Unlimited")) : FString(); };
	PersonalUISettingsConfig::SetEnvForTests(&ConfigEnv);
	ON_SCOPE_EXIT
	{
		PersonalUIKeybinds::SelectCommand(FKey());
		PersonalUISettingsConfig::SetEnvForTests(nullptr);
		PersonalUIScale::SetTestStep(0);
	};
	static const FSlateColorBrush Ground(FLinearColor::FromSRGBColor(FColor(0x30, 0x30, 0x34)));
	const FIntPoint Size = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Settings")), 100);
	struct FShot
	{
		EPersonalUISettingsPage Page;
		const TCHAR* Name;
	};
	for (const FShot& Shot : {FShot{EPersonalUISettingsPage::Character, TEXT("Settings_Character")}, FShot{EPersonalUISettingsPage::Chat, TEXT("Settings_Chat")},
		FShot{EPersonalUISettingsPage::Config, TEXT("Settings_Config")}, FShot{EPersonalUISettingsPage::Keybinds, TEXT("Settings_Keybinds")}})
	{
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), Shot.Page);
		TestFalse(FString(Shot.Name) + TEXT(": no Apply, no Reset"), Page->GetButton(TEXT("Apply")).IsValid() || Page->GetButton(TEXT("Reset")).IsValid());
		TestTrue(FString(Shot.Name) + TEXT(": Defaults"), Page->GetButton(TEXT("Defaults")).IsValid());
		const TSharedRef<SWidget> Root = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground).Padding(0.f)] + SOverlay::Slot()[SNew(SPersonalUIScaler)[Page]];
		SavePng(FString::Printf(TEXT("Fixes/100/%s"), Shot.Name), Render(Root, Size));
		if (Shot.Page == EPersonalUISettingsPage::Keybinds)
		{
			// A selected row: the third command of the group shown.
			const TArray<PersonalUIKeybinds::FCommand> Commands = PersonalUIKeybinds::CommandsOf(Page->GetKeyGroup());
			if (TestTrue(TEXT("Keybinds: commands"), Commands.Num() > 3))
			{
				PersonalUIKeybinds::SelectCommand(Commands[2].Key);
				SavePng(TEXT("Fixes/100/Keybinds_SelectedRow"), Render(Root, Size));
				TestTrue(TEXT("Keybinds: the row selected"), Page->GetKeyRow(Commands[2].Key).IsValid() && Page->GetKeyRow(Commands[2].Key)->IsSelected());
				PersonalUIKeybinds::SelectCommand(FKey());
			}
		}
	}
	// The Defaults question.
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("SettingsDefaults");
	Form.Text = PersonalUISettings::DefaultsQuestion;
	Form.Buttons = {TEXT("Defaults"), TEXT("Cancel")};
	Form.Cancel = TEXT("Cancel");
	TestEqual(TEXT("the question's buttons: Defaults at the left, Cancel at the right"), FString::Join(Form.ShownButtons(), TEXT("|")), FString(TEXT("Defaults|Cancel")));
	const TSharedRef<SPersonalUIConfirm> Question = SNew(SPersonalUIConfirm).Form(Form);
	const TSharedRef<SWidget> QuestionRoot = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground).Padding(0.f)]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SPersonalUIScaler)[Question]];
	SavePng(TEXT("Fixes/100/Defaults_Question"), Render(QuestionRoot, FIntPoint(640, 320)));
	// Interface v179 fixes: Config after an import (as the mock-up Config_AC2_Options.png, right): his status line under the field, the
	// five AC2 rows available, the first three on.
	ConfigEnv.LegionsCache = [](bool& E, bool& C, bool& T, bool& G, bool& B) { E = C = T = G = B = true; return true; };
	ConfigEnv.Import = [](const FString&, FString&) { return true; };
	PersonalUISettingsConfig::ResetForTests();
	for (const TCHAR* Key : {TEXT("LegionsGround"), TEXT("LegionsGrass"), TEXT("LegionsGroundCover")})
	{
		ACERuntimeOptions::Set(Key, 1.f);
	}
	PersonalUISettingsConfig::SetText(TEXT("LegionsDatPath"), TEXT("C:/AC2"));
	PersonalUISettingsConfig::ImportLegions();
	{
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
		TestEqual(TEXT("Config after an import: his status line"), Page->GetConfigStatusText(), FString(TEXT("Imported. Choose the artwork to use.")));
		const TSharedRef<SWidget> Root = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground).Padding(0.f)] + SOverlay::Slot()[SNew(SPersonalUIScaler)[Page]];
		SavePng(TEXT("Fixes/100/Config_AC2_Imported"), Render(Root, Size));
	}
	for (const TCHAR* Key : {TEXT("LegionsGround"), TEXT("LegionsGrass"), TEXT("LegionsGroundCover")})
	{
		ACERuntimeOptions::Set(Key, 0.f);
	}
	PersonalUISettingsConfig::ResetForTests();
	// Plan 47: Config scrolled to User Interface Options, the four terrain rows after Rotate Compass with Character (their state at first).
	PersonalUITerrain::ResetOptionsForTests();
	{
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
		const FIntRect* Rotate = Page->GetPlaced().Find(TEXT("content:toggle Rotate Compass with Character"));
		Rotate = Rotate ? Rotate : Page->GetPlaced().Find(TEXT("content:check Rotate Compass with Character"));
		if (TestTrue(TEXT("Config: the Rotate Compass with Character row"), Rotate != nullptr && Page->GetScrollBox().IsValid()))
		{
			Page->GetScrollBox()->SetOffsetPx(float(Rotate->Min.Y - 120));
		}
		const TSharedRef<SWidget> Root = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground).Padding(0.f)] + SOverlay::Slot()[SNew(SPersonalUIScaler)[Page]];
		Render(Root, Size);
		SavePng(TEXT("Fixes/100/Config_Terrain_Options"), Render(Root, Size));
	}
	return true;
}

#endif
