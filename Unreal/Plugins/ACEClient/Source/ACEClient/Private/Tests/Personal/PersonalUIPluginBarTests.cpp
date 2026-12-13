#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Input/Events.h"
#include "Input/HittestGrid.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "UObject/StrongObjectPtr.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"
#include "Mods/ACEPluginDesktop.h"
#include "Mods/ACEPluginPresentation.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPluginBar.h"
#include "Personal/UI/PersonalUIPluginBarWidgets.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISlotGrid.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, the plugin bar (2026-12-03): the layout at the five steps (horizontal, vertical, minimized), a slot's click through the
 * source's seams (his toggle, the layer sent back after an open, the Plugin Manager's panel, a right click doing nothing, his reorder drag,
 * the tooltip with the name only), Minimize, the open outline read as the slots paint, the pinned presses, Minimize alone when minimized
 * and pinned, the saved state's round trip and the first place from his bar, no build per frame, his bar collapsed while the new
 * interface is on or coming on (with no refresh of his), and the pictures at every step.
 */
namespace PersonalUIPluginBarTests
{
	namespace PB = PersonalUIPluginBar;

	int32 Css(float V, int32 Step)
	{
		return PersonalUISizes::CssPx(V, Step);
	}

	/** A settings file and a windows' file of its own, the new interface on, and a source of the test's (recorded calls). */
	struct FBarFixture
	{
		FString PreviousIni;
		FConfigFile File;
		FString WindowsPath;
		PB::FSource Source;
		TArray<FString> Ids = {TEXT("__manager"), TEXT("ucm"), TEXT("waypoint")};
		TSet<FString> Open;
		TArray<FString> Calls;
		bool bVisible = true;
		bool bHorizontal = true;
		bool bMinimized = false;
		int32 Revision = 1;
		int32 Sends = 0;
		bool bReorderAllowed = false;
		FVector2D His = FVector2D(8, 80);
		float Scale = 1.f;
		TMap<FString, UTexture2D*> Textures;

		explicit FBarFixture(const TCHAR* Name)
		{
			PreviousIni = GGameUserSettingsIni;
			const FString Base = FPaths::ProjectSavedDir() / TEXT("Automation") / Name;
			GGameUserSettingsIni = Base + TEXT(".ini");
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			WindowsPath = Base + TEXT(".windows.json");
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIWindows::SetSavePathForTests(WindowsPath);
			FPersonalUIStyle::SetDataDirForTests(FString());
			FPersonalNewInterface::SetActive(true);
			Source.Entries = [this] { return Ids; };
			Source.Signature = [this] { return FString::Printf(TEXT("%s|%d|%s"), bHorizontal ? TEXT("horizontal") : TEXT("vertical"), Revision, *FString::Join(Ids, TEXT("|"))); };
			Source.IsOpen = [this](const FString& Id) { return Open.Contains(Id); };
			Source.Visible = [this] { return bVisible; };
			Source.Horizontal = [this] { return bHorizontal; };
			Source.Minimized = [this] { return bMinimized; };
			Source.Texture = [this](const FString& Id) { UTexture2D* const* T = Textures.Find(Id); return T ? *T : nullptr; };
			Source.Toggle = [this](const FString& Id)
			{
				Calls.Add(FString::Printf(TEXT("%s %s"), Id == PB::ManagerId ? TEXT("panel") : TEXT("toggle"), *Id));
				if (Open.Contains(Id))
				{
					Open.Remove(Id);
				}
				else
				{
					Open.Add(Id);
				}
			};
			Source.SetMinimized = [this](bool bOn) { Calls.Add(FString::Printf(TEXT("minimized %d"), bOn ? 1 : 0)); bMinimized = bOn; };
			Source.Title = [](const FString& Id) { return Id == PB::ManagerId ? FString(TEXT("Plugin Manager")) : Id; };
			Source.BeginReorder = [this](const FString& Id)
			{
				Calls.Add(FString::Printf(TEXT("reorder %s %s"), *Id, bReorderAllowed ? TEXT("started") : TEXT("refused")));
				return bReorderAllowed ? FReply::Handled() : FReply::Unhandled();
			};
			Source.SendNewWindowsBack = [this] { ++Sends; };
			Source.HisPlace = [this] { return His; };
			Source.SlateScale = [this] { return Scale; };
			PB::SetSourceForTests(&Source);
			PB::ResetForTests();
		}

		~FBarFixture()
		{
			PB::ResetForTests();
			PB::SetSourceForTests(nullptr);
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::SetSavePathForTests(FString());
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
			GGameUserSettingsIni = PreviousIni;
		}

		FString Joined() const
		{
			return FString::Join(Calls, TEXT("; "));
		}

		/** The bar opened at a step on a screen, its top left at a point. */
		void ShowAt(int32 Step, FIntPoint Screen, FIntPoint At)
		{
			PersonalUIScale::SetTestStep(Step);
			FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
			Desk.SetScreen(Screen, Step);
			PB::SyncForTests();
			Desk.MoveTo(PB::WindowId, At);
		}
	};

	// --- Slate's input path (a copy of the Shortcut Menu tests' scene) -----------------------------------------------------------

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

		void TickOnce(float Delta = .016f)
		{
			Window->Tick(FGeometry::MakeRoot(FVector2D(Size), FSlateLayoutTransform()), FApp::GetCurrentTime(), Delta);
		}

		static FPointerEvent Event(FIntPoint P, FKey Button, bool bHeld)
		{
			const FVector2D At = FVector2D(P) + FVector2D(0.5, 0.5);
			TSet<FKey> Pressed;
			if (bHeld)
			{
				Pressed.Add(Button);
			}
			return FPointerEvent(0, At, At, Pressed, Button, 0.f, FModifierKeysState());
		}

		static bool IsWindowWidget(const SWidget& Widget)
		{
			return Widget.GetType() == FName(TEXT("SVirtualWindow")) || Widget.GetType() == FName(TEXT("SWindow"));
		}

		TSharedPtr<SWidget> Press(FIntPoint P, FKey Button = EKeys::LeftMouseButton)
		{
			Paint();
			const TArray<FWidgetAndPointer> Path = Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false);
			const FPointerEvent Down = Event(P, Button, true);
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

		void Release(FIntPoint P, FKey Button = EKeys::LeftMouseButton)
		{
			if (Handler.IsSet())
			{
				const FWidgetAndPointer H = Handler.GetValue();
				Handler.Reset();
				H.Widget->OnMouseButtonUp(H.Geometry, Event(P, Button, false));
			}
		}

		TSharedPtr<SWidget> Click(FIntPoint P, FKey Button = EKeys::LeftMouseButton)
		{
			const TSharedPtr<SWidget> Took = Press(P, Button);
			Release(P, Button);
			Paint();
			return Took;
		}

		/** A press here goes to a piece of the new interface (a visible blocker is under it), not to the world. */
		bool IsOverPiece(FIntPoint P)
		{
			Paint();
			return IsOverPieceNow(P);
		}

		/** The same as last painted. */
		bool IsOverPieceNow(FIntPoint P)
		{
			for (const FWidgetAndPointer& Each : Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false))
			{
				if (Each.Widget->GetTag() == FName(PersonalUIHit::BlockerTag) && Each.Widget->GetVisibility() == EVisibility::Visible)
				{
					return true;
				}
			}
			return false;
		}
	};

	TSharedRef<SWidget> DeskRoot()
	{
		return SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()];
	}

	TSharedPtr<SPersonalUIPluginBarWidget> Bar()
	{
		const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(PB::WindowId);
		return W ? SPersonalUIPluginBarWidget::FindIn(W->GetContent()) : nullptr;
	}

	FIntPoint Middle(const FIntRect& R)
	{
		return R.Min + R.Size() / 2;
	}

	// --- Pictures (copies of the Shortcut Menu tests' helpers) ---------------------------------------------------------------------

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[FMath::Clamp(Y, 0, H - 1) * W + FMath::Clamp(X, 0, W - 1)]; }
	};

	FString PictureDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUIPictures="), Dir) ? Dir : FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI");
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

	/** A patterned backdrop standing in for the world (16 px squares in three colors), as the Shortcut Menu's pinned pictures. */
	class SBackdrop : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SBackdrop) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
			FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
		{
			static const FLinearColor Colors[3] = {FLinearColor(FColor(0x4a, 0x6a, 0x5a)), FLinearColor(FColor(0x8a, 0x9a, 0xa8)), FLinearColor(FColor(0x6a, 0x50, 0x40))};
			const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
			const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
			for (int32 Y = 0; Y < Size.Y; Y += 16)
			{
				for (int32 X = 0; X < Size.X; X += 16)
				{
					FSlateDrawElement::MakeBox(OutDrawElements, LayerId, PersonalUIPaint::Px(AllottedGeometry, float(X), float(Y), 16.f, 16.f), White, ESlateDrawEffect::None,
						Colors[(X / 16 + 2 * (Y / 16)) % 3]);
				}
			}
			return LayerId + 1;
		}
	};

	bool IsGold(const FColor& C)
	{
		// gold-300 (#e0c77e) as drawn.
		return FMath::Abs(int32(C.R) - 224) <= 12 && FMath::Abs(int32(C.G) - 199) <= 12 && FMath::Abs(int32(C.B) - 126) <= 14;
	}

	/** A widget tagged so under a root, and whether a collapsed widget lies on the way to it (so it is not shown). */
	bool FindTagged(const TSharedRef<SWidget>& W, FName Tag, bool bHiddenAbove, bool& bOutHidden)
	{
		const bool bHidden = bHiddenAbove || W->GetVisibility() == EVisibility::Collapsed || W->GetVisibility() == EVisibility::Hidden;
		if (W->GetTag() == Tag)
		{
			bOutHidden = bHidden;
			return true;
		}
		FChildren* Children = W->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			if (FindTagged(Children->GetChildAt(I), Tag, bHidden, bOutHidden))
			{
				return true;
			}
		}
		return false;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The layout at the five steps

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPluginBarLayoutTest, "ACE.Personal.UI.PluginBar.Layout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPluginBarLayoutTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPluginBarTests;
	using PersonalUIPluginBarWidgets::FLayoutPx;
	FBarFixture F(TEXT("PersonalUIPluginBarLayout"));
	TArray<FString> Summary;
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		const int32 Slot = PersonalUISlotGrid::SlotPx(Step), Pitch = PersonalUISlotGrid::PitchPx(Step);
		const int32 Button = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
		const int32 Frame = PersonalUIPluginBarWidgets::FramePx(Step);
		TestEqual(FString::Printf(TEXT("%d%%: the icon is 32 css px"), Step), PersonalUIPluginBarWidgets::IconPx(Step), Css(32.f, Step));
		TestEqual(FString::Printf(TEXT("%d%%: the slot is the grid's 40 css px"), Step), Slot, Css(40.f, Step));
		for (const int32 N : {3, 8})
		{
			for (const bool bH : {true, false})
			{
				const FString At = FString::Printf(TEXT("%d%%, %d entries, %s"), Step, N, bH ? TEXT("horizontal") : TEXT("vertical"));
				const FLayoutPx L = PersonalUIPluginBarWidgets::Layout(Step, N, bH, false);
				TestEqual(At + TEXT(": a slot per entry"), L.Slots.Num(), N);
				bool bGrid = true;
				for (int32 I = 0; I < L.Slots.Num(); ++I)
				{
					const FIntRect& S = L.Slots[I];
					bGrid &= S.Width() == Slot && S.Height() == Slot;
					bGrid &= bH ? S.Min.X == L.Slots[0].Min.X + I * Pitch && S.Min.Y == L.Slots[0].Min.Y : S.Min.Y == L.Slots[0].Min.Y + I * Pitch && S.Min.X == L.Slots[0].Min.X;
				}
				TestTrue(At + TEXT(": the slots on the grid (40 css px, pitch 42)"), bGrid);
				TestTrue(At + TEXT(": the slots 8 css px in from the frame at the start"), (bH ? L.Slots[0].Min.X : L.Slots[0].Min.Y) == Frame + Css(8.f, Step));
				TestTrue(At + TEXT(": the buttons are the window buttons' size"), L.Minimize.Width() == Button && L.Pin.Width() == Button && L.Minimize.Height() == Button);
				if (bH)
				{
					TestTrue(At + TEXT(": Minimize above Pin at the right end"), L.Minimize.Min.X == L.Pin.Min.X && L.Pin.Min.Y == L.Minimize.Max.Y + Css(2.f, Step)
						&& L.Minimize.Min.X >= L.Slots.Last().Max.X && L.Pin.Max.X <= L.Box.Max.X);
				}
				else
				{
					TestTrue(At + TEXT(": Minimize left of Pin at the bottom"), L.Minimize.Min.Y == L.Pin.Min.Y && L.Pin.Min.X == L.Minimize.Max.X + Css(2.f, Step)
						&& L.Minimize.Min.Y >= L.Slots.Last().Max.Y && L.Pin.Max.Y <= L.Box.Max.Y);
				}
				// The window on the desk is the layout's size.
				F.Ids.Reset();
				for (int32 I = 0; I < N; ++I)
				{
					F.Ids.Add(I == 0 ? FString(PB::ManagerId) : FString::Printf(TEXT("plugin%d"), I));
				}
				F.bHorizontal = bH;
				F.bMinimized = false;
				F.ShowAt(Step, FIntPoint(Css(1600.f, Step), Css(900.f, Step)), FIntPoint(10, 10));
				TestEqual(At + TEXT(": the window's size"), PersonalUIWindows::Desk().Rect(PB::WindowId).Size(), L.Size);
				Summary.Add(FString::Printf(TEXT("%d%% %d entries %s: %dx%d px"), Step, N, bH ? TEXT("horizontal") : TEXT("vertical"), L.Size.X, L.Size.Y));
			}
		}
		for (const bool bH : {true, false})
		{
			const FLayoutPx M = PersonalUIPluginBarWidgets::Layout(Step, 8, bH, true);
			const FString At = FString::Printf(TEXT("%d%% minimized %s"), Step, bH ? TEXT("horizontal") : TEXT("vertical"));
			TestEqual(At + TEXT(": no slots"), M.Slots.Num(), 0);
			const FIntRect Both(M.Minimize.Min.ComponentMin(M.Pin.Min), M.Minimize.Max.ComponentMax(M.Pin.Max));
			TestTrue(At + TEXT(": only the frame and the two buttons (3 css px around them at their ends)"),
				Both.Min.X - M.Box.Min.X == (bH ? Css(3.f, Step) : (M.Box.Width() - Both.Width()) / 2) && M.Box.Max.Y - Both.Max.Y == (bH ? (M.Box.Height() - Both.Height()) - (M.Box.Height() - Both.Height()) / 2 : Css(3.f, Step)));
			Summary.Add(FString::Printf(TEXT("%d%% minimized %s: %dx%d px"), Step, bH ? TEXT("horizontal") : TEXT("vertical"), M.Size.X, M.Size.Y));
		}
	}
	const FString Out = PictureDir() / TEXT("PluginBar");
	IFileManager::Get().MakeDirectory(*Out, true);
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("PluginBar_Sizes.txt")));
	for (const FString& Line : Summary)
	{
		AddInfo(Line);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// A slot's click through the seams, the right click, the reorder drag, the tooltip, Minimize

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPluginBarClickTest, "ACE.Personal.UI.PluginBar.Click",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPluginBarClickTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPluginBarTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarFixture F(TEXT("PersonalUIPluginBarClick"));
	const FIntPoint Screen(1600, 900);
	F.ShowAt(100, Screen, FIntPoint(300, 400));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUIPluginBarWidget> B = Bar();
	if (!TestTrue(TEXT("the bar"), B.IsValid()) || !TestEqual(TEXT("three slots"), B->GetSlots().Num(), 3))
	{
		return false;
	}
	const FIntPoint W = PersonalUIWindows::Desk().Rect(PB::WindowId).Min;
	const PersonalUIPluginBarWidgets::FLayoutPx& L = B->GetLayout();
	auto SlotAt = [&](int32 I) { return W + Middle(L.Slots[I]); };
	// A click on a plugin opens its window through his toggle; the new windows' layer is then sent back.
	TestTrue(TEXT("a slot takes the press"), Scene.Click(SlotAt(1)) == StaticCastSharedPtr<SWidget>(B->GetSlots()[1]));
	TestEqual(TEXT("the click is his toggle for the entry"), F.Joined(), FString(TEXT("toggle ucm")));
	TestTrue(TEXT("its window is open"), F.Open.Contains(TEXT("ucm")));
	TestEqual(TEXT("after an open the layer is sent back"), F.Sends, 1);
	// A second click closes it; nothing sent back.
	Scene.Click(SlotAt(1));
	TestFalse(TEXT("a second click closes it"), F.Open.Contains(TEXT("ucm")));
	TestEqual(TEXT("a close sends nothing back"), F.Sends, 1);
	// The Plugin Manager's entry: his panel.
	F.Calls.Reset();
	Scene.Click(SlotAt(0));
	TestEqual(TEXT("the Plugin Manager's entry is his panel"), F.Joined(), FString(TEXT("panel __manager")));
	TestEqual(TEXT("the Plugin Manager opened: sent back"), F.Sends, 2);
	// A right click does nothing (taken by the slot, so not the world's either).
	F.Calls.Reset();
	TestTrue(TEXT("a right press is taken by the slot"), Scene.Click(SlotAt(2), EKeys::RightMouseButton) == StaticCastSharedPtr<SWidget>(B->GetSlots()[2]));
	TestEqual(TEXT("a right click does nothing"), F.Joined(), FString());
	// A press released off the slot does not act (every piece acts on release only over it).
	Scene.Press(SlotAt(2));
	Scene.Release(W + FIntPoint(L.Size.X + 40, L.Size.Y + 40));
	TestEqual(TEXT("a release away from the slot does nothing"), F.Joined(), FString());
	// A drag: his reorder drag, under his rule (the seam answers as his CanManipulatePluginWindow("__bar") would).
	const TSharedPtr<SPersonalUIPluginSlot> S2 = B->GetSlots()[2];
	const FGeometry G2 = S2->GetPaintSpaceGeometry();
	const FPointerEvent Drag = FHitScene::Event(SlotAt(2), EKeys::LeftMouseButton, true);
	F.bReorderAllowed = false;
	TestFalse(TEXT("a drag while his rule refuses it starts nothing"), S2->OnDragDetected(G2, Drag).IsEventHandled());
	F.bReorderAllowed = true;
	TestTrue(TEXT("a drag under his rule starts his reorder drag"), S2->OnDragDetected(G2, Drag).IsEventHandled());
	TestEqual(TEXT("the reorder calls"), F.Joined(), FString(TEXT("reorder waypoint refused; reorder waypoint started")));
	// The tooltip: the entry's name in the own tooltip. Fixes A: the name only, so it is as large as a tooltip with that one line.
	S2->ShowTipForTests();
	TestEqual(TEXT("the tooltip's title"), B->GetOpenTipTitle(), FString(TEXT("waypoint")));
	{
		const TSharedPtr<SWidget> Shown = B->GetAnchor()->GetPopup();
		const TSharedRef<SWidget> NameOnly = SNew(SPersonalUITooltip).Title(FText::FromString(TEXT("waypoint")));
		NameOnly->SlatePrepass(1.f);
		if (TestTrue(TEXT("the tooltip is open"), Shown.IsValid()))
		{
			Shown->SlatePrepass(1.f);
			TestTrue(TEXT("the tooltip holds the name only: no status, no hints"), Shown->GetDesiredSize().Equals(NameOnly->GetDesiredSize(), 0.01)
				&& NameOnly->GetDesiredSize().Y > 0.0);
		}
	}
	B->CloseTip();
	// Minimize: his minimized state; the bar is only its frame and buttons, its top left kept; Minimize brings it back.
	F.Calls.Reset();
	const FIntRect Before = PersonalUIWindows::Desk().Rect(PB::WindowId);
	Scene.Click(W + Middle(L.Minimize));
	Scene.TickOnce();
	Scene.Paint();
	TestEqual(TEXT("Minimize sets his minimized state"), F.Joined(), FString(TEXT("minimized 1")));
	const FIntRect Small = PersonalUIWindows::Desk().Rect(PB::WindowId);
	TestEqual(TEXT("minimized: the frame and the two buttons"), Small.Size(), PersonalUIPluginBarWidgets::Layout(100, 3, true, true).Size);
	TestEqual(TEXT("minimized: the top left kept"), Small.Min, Before.Min);
	const TSharedPtr<SPersonalUIPluginBarWidget> B2 = Bar();
	TestTrue(TEXT("minimized: no slots"), B2.IsValid() && B2->GetSlots().Num() == 0);
	if (B2)
	{
		Scene.Click(Small.Min + Middle(B2->GetLayout().Minimize));
		Scene.TickOnce();
		TestEqual(TEXT("Minimize brings it back"), F.Joined(), FString(TEXT("minimized 1; minimized 0")));
		TestEqual(TEXT("whole again"), PersonalUIWindows::Desk().Rect(PB::WindowId), Before);
	}
	// His Expand bar (his state set elsewhere) is followed at the next read.
	F.bMinimized = true;
	PB::SyncForTests();
	TestTrue(TEXT("his minimized state set elsewhere is followed"), PB::IsMinimized());
	F.bMinimized = false;
	PB::SyncForTests();
	TestFalse(TEXT("his Expand bar is followed"), PB::IsMinimized());
	// His Show plugin bar and Horizontal plugin bar.
	F.bHorizontal = false;
	PB::SyncForTests();
	TestTrue(TEXT("Horizontal plugin bar off: vertical"), !PB::IsHorizontal() && PersonalUIWindows::Desk().Rect(PB::WindowId).Height() > PersonalUIWindows::Desk().Rect(PB::WindowId).Width());
	F.bVisible = false;
	PB::SyncForTests();
	TestFalse(TEXT("Show plugin bar off: the bar is not shown"), PersonalUIWindows::IsOpen(PB::WindowId));
	F.bVisible = true;
	PB::SyncForTests();
	TestTrue(TEXT("Show plugin bar on: shown again"), PersonalUIWindows::IsOpen(PB::WindowId));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The open outline follows the open state as the slots paint; no build per frame

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPluginBarNoRebuildTest, "ACE.Personal.UI.PluginBar.NoRebuild",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPluginBarNoRebuildTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPluginBarTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarFixture F(TEXT("PersonalUIPluginBarNoRebuild"));
	const FIntPoint Screen(1600, 900);
	F.ShowAt(100, Screen, FIntPoint(300, 400));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUIPluginBarWidget> B = Bar();
	if (!TestTrue(TEXT("the bar"), B.IsValid()))
	{
		return false;
	}
	const int32 Builds = PB::BuildsForTests();
	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		PB::SyncForTests();
		Scene.TickOnce();
		Scene.Paint();
	}
	TestEqual(TEXT("120 frames with nothing changed: no build"), PB::BuildsForTests(), Builds);
	// The open outline is read as the slots paint: an open and a close build nothing.
	TestFalse(TEXT("closed: no outline"), B->FindSlot(TEXT("ucm"))->IsOpenNow());
	F.Open.Add(TEXT("ucm"));
	PB::SyncForTests();
	Scene.TickOnce();
	Scene.Paint();
	TestTrue(TEXT("open: the outline"), B->FindSlot(TEXT("ucm"))->IsOpenNow());
	TestFalse(TEXT("only on its own slot"), B->FindSlot(TEXT("waypoint"))->IsOpenNow());
	F.Open.Add(PB::ManagerId);
	TestTrue(TEXT("the Plugin Manager's slot while it is open"), B->FindSlot(PB::ManagerId)->IsOpenNow());
	F.Open.Reset();
	PB::SyncForTests();
	Scene.TickOnce();
	Scene.Paint();
	TestEqual(TEXT("opens and closes: no build"), PB::BuildsForTests(), Builds);
	// His order's revision, the enabled set, the orientation and the minimized state each build it once.
	F.Revision++;
	PB::SyncForTests();
	Scene.Paint();
	TestEqual(TEXT("a new order: one build"), PB::BuildsForTests(), Builds + 1);
	F.Ids.Add(TEXT("looteditor"));
	PB::SyncForTests();
	Scene.Paint();
	TestEqual(TEXT("an enabled plugin more: one build"), PB::BuildsForTests(), Builds + 2);
	TestEqual(TEXT("and its slot"), Bar()->GetSlots().Num(), 4);
	PersonalUIScale::SetTestStep(120);
	PersonalUIWindows::Desk().SetScreen(Screen, 120);
	Scene.Paint();
	TestEqual(TEXT("a new Interface Scale step: one build"), PB::BuildsForTests(), Builds + 3);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pinned: the slots and the gaps between them stay with the bar; the band around them goes to the world

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPluginBarPinnedPressesTest, "ACE.Personal.UI.PluginBar.PinnedPresses",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPluginBarPinnedPressesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPluginBarTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarFixture F(TEXT("PersonalUIPluginBarPinnedPresses"));
	const FIntPoint Screen(1600, 900);
	F.ShowAt(100, Screen, FIntPoint(300, 400));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	const TSharedPtr<SPersonalUIPluginBarWidget> B = Bar();
	if (!TestTrue(TEXT("the bar"), B.IsValid()))
	{
		return false;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FIntPoint W = Desk.Rect(PB::WindowId).Min;
	const PersonalUIPluginBarWidgets::FLayoutPx& L = B->GetLayout();
	const int32 MidY = (L.SlotRun.Min.Y + L.SlotRun.Max.Y) / 2;
	const FIntPoint BandLeft = W + FIntPoint(L.Box.Min.X + 2, MidY);
	const FIntPoint BandAbove = W + FIntPoint(Middle(L.Slots[0]).X, L.SlotRun.Min.Y - 3);
	const FIntPoint BandBelow = W + FIntPoint(Middle(L.Slots[0]).X, L.SlotRun.Max.Y + 3);
	const FIntPoint Between = W + FIntPoint(L.Slots[0].Max.X, MidY);
	const FIntPoint Buttons = W + Middle(L.Pin);
	TestTrue(TEXT("not pinned: the band is the bar's"), Scene.IsOverPiece(BandLeft) && Scene.IsOverPiece(BandAbove) && Scene.IsOverPiece(BandBelow));
	// Not pinned and unlocked: a press on the band or a gap moves it (its free parts); on a slot it is the slot's.
	Desk.Options.bUiLocked = false;
	Scene.Press(Between);
	TestTrue(TEXT("unlocked: a press between two slots moves the bar"), Desk.IsDragging() && Desk.GetDragZone() == EPersonalUIZone::Move);
	Scene.Release(Between);
	Scene.Press(BandAbove);
	TestTrue(TEXT("unlocked: a press on the frame band moves the bar"), Desk.IsDragging());
	Scene.Release(BandAbove);
	Scene.Press(W + Middle(L.Slots[1]));
	TestFalse(TEXT("unlocked: a press on a slot is the slot's"), Desk.IsDragging());
	Scene.Release(W + Middle(L.Slots[1]));
	F.Calls.Reset();
	Desk.Options.bUiLocked = true;
	PersonalUIWindows::SetPinned(PB::WindowId, true);
	Scene.Paint();
	TestFalse(TEXT("pinned: a press left of the slots goes to the world"), Scene.IsOverPiece(BandLeft));
	TestFalse(TEXT("pinned: a press above the slots goes to the world"), Scene.IsOverPiece(BandAbove));
	TestFalse(TEXT("pinned: a press below the slots goes to the world"), Scene.IsOverPiece(BandBelow));
	TestFalse(TEXT("pinned: the buttons are hidden and their place is the world's"), Scene.IsOverPiece(Buttons));
	TestTrue(TEXT("pinned: Minimize and Pin hidden"), B->GetMinimizeButton()->GetVisibility() == EVisibility::Collapsed && B->GetPinButton()->GetVisibility() == EVisibility::Collapsed);
	TestTrue(TEXT("pinned: a press between two slots stays with the bar"), Scene.IsOverPiece(Between));
	TestTrue(TEXT("pinned: a slot takes its press"), Scene.Press(W + Middle(L.Slots[1])) == StaticCastSharedPtr<SWidget>(B->GetSlots()[1]));
	Scene.Release(W + Middle(L.Slots[1]));
	TestEqual(TEXT("pinned: a slot's click still works"), F.Joined(), FString(TEXT("toggle ucm")));
	Scene.Press(Between);
	TestFalse(TEXT("pinned: a press between slots does not move it"), Desk.IsDragging());
	Scene.Release(Between);
	// Quick-show: the frame and buttons again, the pin mark green, and the band moves it.
	Desk.Options.bQuickShow = true;
	Scene.Paint();
	TestTrue(TEXT("pinned with Quick-show: the band is the bar's"), Scene.IsOverPiece(BandLeft) && Scene.IsOverPiece(BandAbove));
	TestTrue(TEXT("pinned with Quick-show: the buttons"), B->GetPinButton()->GetVisibility() == EVisibility::Visible);
	TestEqual(TEXT("pinned with Quick-show: the pin mark green"), B->GetPinButton()->GetBrushName(), FName(TEXT("winbtn_pin_on")));
	Scene.Press(BandAbove);
	TestTrue(TEXT("pinned with Quick-show: the band moves it"), Desk.IsDragging());
	Scene.Release(BandAbove);
	TestEqual(TEXT("the slots do not move when Quick-show shows the frame"), Desk.Rect(PB::WindowId).Min, W);
	// Pin pressed with Quick-show unpins it.
	Scene.Click(Buttons);
	TestFalse(TEXT("Pin with Quick-show unpins"), Desk.IsPinned(PB::WindowId));
	Desk.Options.bQuickShow = false;
	// Check 78 fixes 2 (gvbz, 2026-12-12): every point of the slots and the gaps, the slots themselves too, both ways round: the world's check
	// (IsMouseOverBlockingUI) asks for a blocker on the pointer's own path of widgets. One pixel outside is the world's.
	PersonalUIWindows::SetPinned(PB::WindowId, true);
	for (const bool bHorizontal : {true, false})
	{
		F.bHorizontal = bHorizontal;
		PB::SyncForTests();
		Scene.TickOnce();
		Scene.Paint();
		const TSharedPtr<SPersonalUIPluginBarWidget> Now = Bar();
		const FString Way = bHorizontal ? TEXT("pinned, horizontal: ") : TEXT("pinned, vertical: ");
		if (!TestTrue(Way + TEXT("the bar with its slots"), Now.IsValid() && Now->GetSlots().Num() == 3 && (Now->GetLayout().SlotRun.Width() > Now->GetLayout().SlotRun.Height()) == bHorizontal))
		{
			continue;
		}
		const FIntPoint At = Desk.Rect(PB::WindowId).Min;
		const FIntRect Run = Now->GetLayout().SlotRun;
		int32 Points = 0, Through = 0, Outside = 0;
		for (int32 Y = Run.Min.Y - 1; Y <= Run.Max.Y; ++Y)
		{
			for (int32 X = Run.Min.X - 1; X <= Run.Max.X; ++X)
			{
				const bool bIn = X >= Run.Min.X && X < Run.Max.X && Y >= Run.Min.Y && Y < Run.Max.Y;
				const bool bOver = Scene.IsOverPieceNow(At + FIntPoint(X, Y));
				Points += bIn ? 1 : 0;
				Through += bIn && !bOver ? 1 : 0;
				Outside += !bIn && bOver ? 1 : 0;
			}
		}
		TestEqual(Way + FString::Printf(TEXT("of %d points of the slots and gaps, points that let the world through"), Points), Through, 0);
		TestEqual(Way + TEXT("points just outside them that do not go to the world"), Outside, 0);
		for (int32 I = 0; I < 3; ++I)
		{
			const FGeometry& G = Now->GetSlots()[I]->GetCachedGeometry();
			const FVector2D Min(G.GetAbsolutePosition()), Size(G.GetAbsoluteSize());
			const FIntRect& Slot = Now->GetLayout().Slots[I];
			TestEqual(Way + FString::Printf(TEXT("slot %d where it is laid out"), I), FIntPoint(FMath::RoundToInt(Min.X), FMath::RoundToInt(Min.Y)), At + Slot.Min);
			TestEqual(Way + FString::Printf(TEXT("slot %d its size"), I), FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y)), Slot.Size());
		}
	}
	PersonalUIWindows::SetPinned(PB::WindowId, false);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The saved state's round trip, and the first place from his bar

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPluginBarSavedTest, "ACE.Personal.UI.PluginBar.Saved",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPluginBarSavedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPluginBarTests;
	FBarFixture F(TEXT("PersonalUIPluginBarSaved"));
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	PersonalUIScale::SetTestStep(100);
	Desk.SetScreen(FIntPoint(1600, 900), 100);
	// No saved place, Slate's scale not known yet: it waits.
	F.His = FVector2D(100, 200);
	F.Scale = 0.f;
	PB::SyncForTests();
	TestFalse(TEXT("with Slate's scale unknown nothing is placed"), PB::PlaceFromHisOnce());
	F.Scale = 1.25f;
	TestTrue(TEXT("the first place comes from his bar"), PB::PlaceFromHisOnce());
	TestEqual(TEXT("his saved place times Slate's scale"), Desk.Rect(PB::WindowId).Min, FIntPoint(125, 250));
	TestFalse(TEXT("converted once"), PB::PlaceFromHisOnce());
	// Moved and pinned: saved per computer in the windows' file.
	Desk.MoveTo(PB::WindowId, FIntPoint(300, 410));
	PersonalUIWindows::SetPinned(PB::WindowId, true);
	PersonalUIWindows::Save();
	FString Text;
	TSharedPtr<FJsonObject> Json;
	const bool bRead = FFileHelper::LoadFileToString(Text, *F.WindowsPath) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) && Json;
	const TSharedPtr<FJsonObject>* Windows = nullptr;
	const TSharedPtr<FJsonObject>* Mine = nullptr;
	TestTrue(TEXT("the windows' file holds the bar"), bRead && Json->TryGetObjectField(TEXT("windows"), Windows) && (*Windows)->TryGetObjectField(PB::WindowId, Mine));
	bool bPinned = false;
	TestTrue(TEXT("with its pin"), Mine && (*Mine)->TryGetBoolField(TEXT("pinned"), bPinned) && bPinned);
	// Read again from the file (as at the next start): the same place and pin; his place is not used again.
	PersonalUIWindows::CloseAll();
	PersonalUIWindows::SetSavePathForTests(F.WindowsPath);
	F.His = FVector2D(8, 80);
	PB::ResetForTests();
	PB::SyncForTests();
	TestFalse(TEXT("a saved place: his is not used"), PB::PlaceFromHisOnce());
	TestEqual(TEXT("the saved place back"), Desk.Rect(PB::WindowId).Min, FIntPoint(300, 410));
	TestTrue(TEXT("the pin back"), Desk.IsPinned(PB::WindowId));
	// The Shortcut Menu's opacity is not the bar's: its spec is its own, the snap and pin the windows'.
	const FPersonalUIWindowSpec* Spec = Desk.FindSpec(PB::WindowId);
	TestTrue(TEXT("snaps, pins, no resize, no Close, saved by the desk"), Spec && Spec->Snaps() && Spec->bPin && Spec->Resize == EPersonalUIResize::None && !Spec->bClose && !Spec->bOwnSave);
	PersonalUIWindows::SetPinned(PB::WindowId, false);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// His bar collapsed while the own bar shows

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPluginBarHisHiddenTest, "ACE.Personal.UI.PluginBar.HisBarHidden",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPluginBarHisHiddenTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPluginBarTests;
	FBarFixture F(TEXT("PersonalUIPluginBarHisHidden"));
	// His subsystem alone, not initialized (no settings file read, no other subsystem started): his defaults.
	TStrongObjectPtr<UGameInstance> GI(NewObject<UGameInstance>());
	TStrongObjectPtr<UACEPluginSubsystem> Owner(NewObject<UACEPluginSubsystem>(GI.Get()));
	UACEPluginSubsystem* H = Owner.Get();
	if (!TestNotNull(TEXT("his plugin subsystem"), H))
	{
		return false;
	}
	const FName Handle(TEXT("PluginBarHandle"));
	// The own bar shown: his bar is collapsed at his refresh.
	PersonalUIScale::SetTestStep(100);
	PersonalUIWindows::Desk().SetScreen(FIntPoint(1600, 900), 100);
	PB::SyncForTests();
	TestTrue(TEXT("the own bar shows"), PB::IsShown() && PersonalPluginBarReplaced());
	const TSharedRef<SACEPluginDesktop> Dock = SNew(SACEPluginDesktop).Host(H);
	Dock->Refresh();
	bool bHidden = false;
	TestTrue(TEXT("his bar's handle is in his desktop"), FindTagged(Dock, Handle, false, bHidden));
	TestTrue(TEXT("his bar is not visible while the own bar shows"), bHidden);
	// Fixes A: the own bar's window not open yet (Show plugin bar just turned on: his refresh comes before the own window opens): his bar
	// is not drawn, not for one frame.
	PersonalUIWindows::Close(PB::WindowId, TEXT("test"));
	TestTrue(TEXT("the new interface on, the own bar's window not open yet: his bar is replaced all the same"), !PB::IsShown() && PersonalPluginBarReplaced());
	Dock->Refresh();
	FindTagged(Dock, Handle, false, bHidden);
	TestTrue(TEXT("his refresh before the own window opens: his bar is not visible"), bHidden);
	// The new interface off: his bar as before, by his own option; read at the next paint, with no refresh of his.
	FPersonalNewInterface::SetActive(false);
	TestFalse(TEXT("the new interface off: his bar is not replaced"), PersonalPluginBarReplaced());
	Dock->SlatePrepass(1.f);
	FindTagged(Dock, Handle, false, bHidden);
	TestEqual(TEXT("his bar follows his Show plugin bar again, with no refresh of his"), !bHidden, H->IsPluginBarVisible());
	// About to come on (world entry before the switch applied it, the switch itself): hidden already.
	bool bComing = true;
	F.Source.ComingOn = [&bComing] { return bComing; };
	TestTrue(TEXT("the new interface coming on: his bar is replaced"), PersonalPluginBarReplaced());
	Dock->SlatePrepass(1.f);
	FindTagged(Dock, Handle, false, bHidden);
	TestTrue(TEXT("coming on: his bar is not visible at the next paint"), bHidden);
	bComing = false;
	Dock->SlatePrepass(1.f);
	FindTagged(Dock, Handle, false, bHidden);
	TestEqual(TEXT("not coming on after all (the switch waits): his bar by his own option"), !bHidden, H->IsPluginBarVisible());
	F.Source.ComingOn = nullptr;
	// On at the switch: hidden at the next paint, with no refresh of his.
	FPersonalNewInterface::SetActive(true);
	Dock->SlatePrepass(1.f);
	FindTagged(Dock, Handle, false, bHidden);
	TestTrue(TEXT("the switch to the new interface: his bar is not visible at the next paint"), bHidden);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Fixes A: minimized and pinned together, Minimize stays visible, alone

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPluginBarMinimizedPinnedTest, "ACE.Personal.UI.PluginBar.MinimizedPinned",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPluginBarMinimizedPinnedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPluginBarTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FBarFixture F(TEXT("PersonalUIPluginBarMinimizedPinned"));
	ON_SCOPE_EXIT { PersonalUIWindows::SetPinned(PB::WindowId, false); };
	const FIntPoint Screen(1600, 900);
	F.bMinimized = true;
	F.ShowAt(100, Screen, FIntPoint(300, 400));
	FHitScene Scene(DeskRoot(), Screen);
	Scene.Paint();
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	TSharedPtr<SPersonalUIPluginBarWidget> B = Bar();
	if (!TestTrue(TEXT("the bar, minimized"), B.IsValid() && PB::IsMinimized() && B->GetSlots().Num() == 0))
	{
		return false;
	}
	const FIntRect Small = Desk.Rect(PB::WindowId);
	const PersonalUIPluginBarWidgets::FLayoutPx L = B->GetLayout();
	const FIntPoint OnMinimize = Small.Min + Middle(L.Minimize), OnPin = Small.Min + Middle(L.Pin), OnFrame = Small.Min + FIntPoint(1, 1);
	auto Shows = [](const TSharedPtr<SPersonalUIWindowButton>& Button) { return Button.IsValid() && Button->GetVisibility() == EVisibility::Visible; };
	// Minimized, not pinned: as built, the frame and the two buttons.
	TestTrue(TEXT("minimized, not pinned: the frame and both buttons"), B->IsChromeShown() && Shows(B->GetMinimizeButton()) && Shows(B->GetPinButton()));
	// Minimized and pinned: Minimize alone, no frame, no Pin.
	PersonalUIWindows::SetPinned(PB::WindowId, true);
	Scene.Paint();
	TestFalse(TEXT("minimized and pinned: no frame"), B->IsChromeShown());
	TestTrue(TEXT("minimized and pinned: Minimize stays visible"), Shows(B->GetMinimizeButton()) && B->IsMinimizeShown());
	TestFalse(TEXT("minimized and pinned: no Pin"), Shows(B->GetPinButton()));
	TestFalse(TEXT("minimized and pinned: Pin's place is the world's"), Scene.IsOverPiece(OnPin));
	TestFalse(TEXT("minimized and pinned: the frame's place is the world's"), Scene.IsOverPiece(OnFrame));
	TestEqual(TEXT("minimized and pinned: the window's rectangle stays"), Desk.Rect(PB::WindowId), Small);
	// Check 78 fixes 2 (gvbz, 2026-12-12): Minimize, shown alone, keeps the pointer from the world; every other point of the window does not.
	int32 Through = 0, Outside = 0;
	for (int32 Y = 0; Y < Small.Height(); ++Y)
	{
		for (int32 X = 0; X < Small.Width(); ++X)
		{
			const bool bOver = Scene.IsOverPieceNow(Small.Min + FIntPoint(X, Y));
			const bool bIn = L.Minimize.Contains(FIntPoint(X, Y));
			Through += bIn && !bOver ? 1 : 0;
			Outside += !bIn && bOver ? 1 : 0;
		}
	}
	TestEqual(FString::Printf(TEXT("minimized and pinned: of Minimize's %d points, points that let the world through"), L.Minimize.Area()), Through, 0);
	TestEqual(TEXT("minimized and pinned: points outside Minimize that do not go to the world"), Outside, 0);
	// A click on it brings the bar back, with no Quick-show.
	F.Calls.Reset();
	TestTrue(TEXT("Minimize takes the click"), Scene.Click(OnMinimize) == StaticCastSharedPtr<SWidget>(B->GetMinimizeButton()));
	Scene.TickOnce();
	Scene.Paint();
	TestEqual(TEXT("the click switches his minimized state off"), F.Joined(), FString(TEXT("minimized 0")));
	B = Bar();
	TestTrue(TEXT("the bar is back with its slots, still pinned, with no Quick-show"), B.IsValid() && !PB::IsMinimized() && B->GetSlots().Num() == 3
		&& Desk.IsPinned(PB::WindowId) && !Desk.Options.bQuickShow);
	// Pinned and not minimized: as built, the slots alone.
	TestTrue(TEXT("pinned, not minimized: Minimize and Pin hidden"), B.IsValid() && !Shows(B->GetMinimizeButton()) && !Shows(B->GetPinButton()) && !B->IsMinimizeShown());
	TestFalse(TEXT("pinned, not minimized: Minimize's unseen place is the world's"), B.IsValid() && Scene.IsOverPiece(Desk.Rect(PB::WindowId).Min + Middle(B->GetLayout().Minimize)));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The pictures at every step

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPluginBarPicturesTest, "ACE.Personal.UI.PluginBar.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPluginBarPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPluginBarTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FBarFixture F(TEXT("PersonalUIPluginBarPictures"));
	ON_SCOPE_EXIT { PersonalUIWindows::SetPinned(PB::WindowId, false); };
	// A plugin's own PNG: the example plugin's 128 px sigil, loaded through his image cache as his badge does.
	FACEPluginImageCache Images;
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("ACEClient"));
	const FString Example = Plugin ? Plugin->GetBaseDir() / TEXT("Docs/Plugins/Examples/graphics_gallery") : FString();
	UTexture2D* Sigil = Example.IsEmpty() ? nullptr : Images.Load(Example, TEXT("sigil.png"));
	TestNotNull(TEXT("the example plugin's PNG icon"), Sigil);
	const TArray<FString> Plain = {TEXT("__manager"), TEXT("ucm"), TEXT("waypoint"), TEXT("waypoint.map"), TEXT("looteditor"), TEXT("newinterface")};
	const FString Out = PictureDir() / TEXT("PluginBar");
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	struct FCase
	{
		const TCHAR* Name;
		bool bHorizontal;
		bool bMinimized;
		bool bPinned;
		bool bQuickShow;
		bool bIcons;
	};
	const FCase Cases[] = {
		{TEXT("Default"), true, false, false, false, false},
		{TEXT("Pinned"), true, false, true, false, false},
		{TEXT("PinnedQuickShow"), true, false, true, true, false},
		{TEXT("Minimized"), true, true, false, false, false},
		{TEXT("Vertical"), false, false, false, false, false},
		{TEXT("Icons"), true, false, false, false, true},
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		for (const FCase& C : Cases)
		{
			const FString At = FString::Printf(TEXT("%d%% %s"), Step, C.Name);
			F.Ids = C.bIcons ? TArray<FString>{TEXT("__manager"), TEXT("ucm"), TEXT("graphics_gallery"), TEXT("looteditor"), TEXT("newinterface")} : Plain;
			F.Textures.Reset();
			if (C.bIcons && Sigil)
			{
				F.Textures.Add(TEXT("graphics_gallery"), Sigil);
			}
			F.Open = {TEXT("waypoint")};
			F.bHorizontal = C.bHorizontal;
			F.bMinimized = C.bMinimized;
			F.Revision++;
			Desk.Options = FPersonalUIDeskOptions();
			const FIntPoint Screen(Css(500.f, Step), Css(420.f, Step));
			F.ShowAt(Step, Screen, FIntPoint(Css(40.f, Step), Css(40.f, Step)));
			PersonalUIWindows::SetPinned(PB::WindowId, C.bPinned);
			Desk.Options.bQuickShow = C.bQuickShow;
			const TSharedRef<SWidget> Scene = SNew(SOverlay) + SOverlay::Slot()[SNew(SBackdrop)] + SOverlay::Slot()[DeskRoot()];
			const FPicture Backdrop = Render(SNew(SBackdrop), Screen);
			Render(Scene, Screen);
			const FPicture Picture = Render(Scene, Screen);
			const TSharedPtr<SPersonalUIPluginBarWidget> B = Bar();
			if (!TestTrue(At + TEXT(": the bar"), B.IsValid()))
			{
				continue;
			}
			const FIntRect Win = Desk.Rect(PB::WindowId);
			const PersonalUIPluginBarWidgets::FLayoutPx& L = B->GetLayout();
			TestEqual(At + TEXT(": the window is the layout's size"), Win.Size(), L.Size);
			const int32 M = Css(8.f, Step);
			const FIntRect Around(Win.Min - FIntPoint(M, M), Win.Max + FIntPoint(M, M));
			SavePng(Out / FString::Printf(TEXT("%d/PluginBar_%s.png"), Step, C.Name), Crop(Picture, Around));
			const int32 Line = PersonalUIShortcutBarsWidgets::SlotLineWidthPx(Step);
			// The open outline on the open entry's slot only (gold-300 just inside the slot line).
			if (!C.bMinimized)
			{
				const int32 OpenIndex = F.Ids.IndexOfByKey(TEXT("waypoint"));
				for (int32 I = 0; I < L.Slots.Num(); ++I)
				{
					const FIntRect S(Win.Min + L.Slots[I].Min, Win.Min + L.Slots[I].Max);
					const FColor Ring = Picture.At(S.Min.X + Line, (S.Min.Y + S.Max.Y) / 2);
					if (I == OpenIndex)
					{
						TestTrue(At + FString::Printf(TEXT(": the open entry's slot has the gold outline (%d,%d,%d)"), Ring.R, Ring.G, Ring.B), IsGold(Ring));
					}
					else if (I == 0)
					{
						TestFalse(At + TEXT(": a closed entry's slot has none"), IsGold(Ring));
					}
				}
			}
			// Pinned without Quick-show: outside the slots only the backdrop.
			if (C.bPinned && !C.bQuickShow)
			{
				int64 Compared = 0, Differing = 0;
				for (int32 Y = Around.Min.Y; Y < Around.Max.Y; ++Y)
				{
					for (int32 X = Around.Min.X; X < Around.Max.X; ++X)
					{
						const FIntPoint P(X - Win.Min.X, Y - Win.Min.Y);
						if (L.Slots.ContainsByPredicate([P](const FIntRect& R) { return R.Contains(P); }))
						{
							continue;
						}
						const FColor A = Backdrop.At(X, Y), Q = Picture.At(X, Y);
						++Compared;
						Differing += FMath::Max3(FMath::Abs(A.R - Q.R), FMath::Abs(A.G - Q.G), FMath::Abs(A.B - Q.B)) > 1 ? 1 : 0;
					}
				}
				TestTrue(At + FString::Printf(TEXT(": pinned, outside the slots only the backdrop (%lld compared, %lld differ)"), Compared, Differing), Compared > 1000 && Differing == 0);
			}
			// The frame shown: the thin line on the window's second pixel ring.
			if (!C.bPinned || C.bQuickShow)
			{
				const int32 One = PersonalUIPluginBarWidgets::FramePx(Step) / 2;
				const FColor T = Picture.At(Win.Min.X + One, (Win.Min.Y + Win.Max.Y) / 2);
				const FColor Want = PersonalUIPaint::ThinLine().ToFColor(true);
				TestTrue(At + FString::Printf(TEXT(": the thin line (%d,%d,%d)"), T.R, T.G, T.B), FMath::Abs(T.R - Want.R) <= 6 && FMath::Abs(T.G - Want.G) <= 6 && FMath::Abs(T.B - Want.B) <= 6);
			}
			Desk.Options.bQuickShow = false;
			PersonalUIWindows::SetPinned(PB::WindowId, false);
		}
	}
	// A close look at the icons at 100%: the PNG and the emblems four times larger (nearest pixel).
	if (Sigil && PersonalUITestSteps::Steps().Contains(100))
	{
		F.Ids = {TEXT("__manager"), TEXT("ucm"), TEXT("graphics_gallery"), TEXT("looteditor"), TEXT("newinterface")};
		F.Textures = {{TEXT("graphics_gallery"), Sigil}};
		F.bHorizontal = true;
		F.bMinimized = false;
		F.Revision++;
		const FIntPoint Screen(500, 420);
		F.ShowAt(100, Screen, FIntPoint(40, 40));
		const FPicture Picture = Render(SNew(SOverlay) + SOverlay::Slot()[SNew(SBackdrop)] + SOverlay::Slot()[DeskRoot()], Screen);
		const FIntRect Win = Desk.Rect(PB::WindowId);
		const FPicture Small = Crop(Picture, Win);
		FPicture Big;
		Big.W = Small.W * 4;
		Big.H = Small.H * 4;
		Big.Pixels.SetNumUninitialized(Big.W * Big.H);
		for (int32 Y = 0; Y < Big.H; ++Y)
		{
			for (int32 X = 0; X < Big.W; ++X)
			{
				Big.Pixels[Y * Big.W + X] = Small.At(X / 4, Y / 4);
			}
		}
		SavePng(Out / TEXT("100/PluginBar_Icons_x4.png"), Big);
	}
	return true;
}

// Hide UI prompt, step 7: the Development Dashboard (ClientMods\devdash, gvbz's own plugin) has its own icon on the bar: the sliders,
// images\devdash.png (32 by 32), named in its manifest's presentation; the New Interface entry keeps his emblem. A picture at 100%.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPluginBarDevDashIconTest, "ACE.Personal.UI.PluginBar.DevDashIcon",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPluginBarDevDashIconTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPluginBarTests;
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("ACEClient"));
	const FString Folder = Plugin ? Plugin->GetBaseDir() / TEXT("ClientMods/devdash") : FString();
	FString Text;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("the Development Dashboard's manifest"), !Folder.IsEmpty() && FFileHelper::LoadFileToString(Text, *(Folder / TEXT("plugin.json")))
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Manifest) && Manifest.IsValid()))
	{
		return false;
	}
	const TSharedPtr<FJsonObject>* Presentation = nullptr;
	FString Error;
	TestTrue(TEXT("its presentation is valid for his plugin host"), Manifest->TryGetObjectField(TEXT("presentation"), Presentation) && ACEPluginPresentation::Valid(*Presentation, Error));
	FString Icon;
	TestTrue(TEXT("its icon: devdash.png"), Presentation && (*Presentation)->TryGetStringField(TEXT("icon"), Icon) && Icon == TEXT("devdash.png"));
	// As his host reads it (FACEClientPlugin::DisplayIcon) and the bar loads it (PersonalUIPluginBar's Texture: his image cache).
	FACEClientPlugin Entry;
	Entry.Manifest = Manifest;
	TestEqual(TEXT("DisplayIcon reads it"), Entry.DisplayIcon(), FString(TEXT("devdash.png")));
	FACEPluginImageCache Images;
	UTexture2D* Texture = Images.Load(Folder, Entry.DisplayIcon());
	if (!TestNotNull(TEXT("the picture loads from its images folder"), Texture))
	{
		return false;
	}
	TestTrue(TEXT("32 by 32, as the other bar icons"), Texture->GetSizeX() == 32 && Texture->GetSizeY() == 32);
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): the picture skipped."));
		return true;
	}
	FBarFixture F(TEXT("PersonalUIPluginBarDevDash"));
	F.Ids = {TEXT("__manager"), TEXT("devdash"), TEXT("newinterface")};
	F.Textures.Add(TEXT("devdash"), Texture);
	F.Revision++;
	PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
	const int32 Step = 100;
	const FIntPoint Screen(Css(500.f, Step), Css(420.f, Step));
	F.ShowAt(Step, Screen, FIntPoint(Css(40.f, Step), Css(40.f, Step)));
	const TSharedRef<SWidget> Scene = SNew(SOverlay) + SOverlay::Slot()[SNew(SBackdrop)] + SOverlay::Slot()[DeskRoot()];
	Render(Scene, Screen);
	const FPicture Picture = Render(Scene, Screen);
	const TSharedPtr<SPersonalUIPluginBarWidget> B = Bar();
	if (!TestTrue(TEXT("the bar"), B.IsValid()))
	{
		return false;
	}
	const FIntRect Win = PersonalUIWindows::Desk().Rect(PB::WindowId);
	const PersonalUIPluginBarWidgets::FLayoutPx& L = B->GetLayout();
	const int32 M = Css(8.f, Step);
	SavePng(PictureDir() / TEXT("PluginBar") / TEXT("100/PluginBar_DevDash.png"), Crop(Picture, FIntRect(Win.Min - FIntPoint(M, M), Win.Max + FIntPoint(M, M))));
	if (!TestTrue(TEXT("three slots"), L.Slots.Num() == 3))
	{
		return false;
	}
	const FIntRect Dash(Win.Min + L.Slots[1].Min, Win.Min + L.Slots[1].Max), New(Win.Min + L.Slots[2].Min, Win.Min + L.Slots[2].Max);
	int32 Differing = 0;
	for (int32 Y = 0; Y < Dash.Height(); ++Y)
	{
		for (int32 X = 0; X < Dash.Width(); ++X)
		{
			const FColor A = Picture.At(Dash.Min.X + X, Dash.Min.Y + Y), Q = Picture.At(New.Min.X + X, New.Min.Y + Y);
			Differing += (FMath::Abs(int32(A.R) - Q.R) + FMath::Abs(int32(A.G) - Q.G) + FMath::Abs(int32(A.B) - Q.B)) > 24 ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("the Development Dashboard's slot shows its own icon, not the New Interface entry's (%d pixels differ)"), Differing), Differing > 100);
	const TSharedPtr<SPersonalUIPluginSlot> NewSlot = B->FindSlot(TEXT("newinterface"));
	TestTrue(TEXT("the New Interface entry keeps his emblem (no picture of its own)"), NewSlot.IsValid() && !F.Textures.Contains(TEXT("newinterface")));
	return true;
}

#endif
