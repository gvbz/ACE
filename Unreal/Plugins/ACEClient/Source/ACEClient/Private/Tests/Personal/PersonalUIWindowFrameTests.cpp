#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "Dom/JsonObject.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Slate/WidgetRenderer.h"
#include "Brushes/SlateColorBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "Input/HittestGrid.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/App.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SVirtualWindow.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIFrameTest.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Tests/Personal/PersonalUIGroundCheck.h"

namespace PersonalUIWindowFrameTests
{
	using PersonalUISizes::ESize;

	const FPersonalUIWindowSpec& Spec(const TCHAR* Id)
	{
		return *PersonalUIFrameTest::FindSpec(Id);
	}

	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/**
	 * A desk of its own with some of the test windows, kept on screen, snapping on, the UI locked (the client's default) and
	 * Quick-show held (Left Control): locked, a window moves or resizes only then (2026-11-26). The tests of the lock rule set
	 * the lock and let Quick-show go themselves.
	 */
	FPersonalUIDesk MakeDesk(FIntPoint Screen, int32 Step, TArray<const TCHAR*> Ids)
	{
		FPersonalUIDesk D;
		D.Options.bQuickShow = true;
		D.SetScreen(Screen, Step);
		for (const TCHAR* Id : Ids)
		{
			D.Open(Spec(Id));
		}
		return D;
	}

	/** The middle of the title bar (or of the move band of a window with no title bar), from the window's top left. */
	FIntPoint MovePoint(const FPersonalUIDesk& D, const FString& Id)
	{
		const FIntRect R = D.Rect(Id);
		const int32 F = D.FramePx(Id), T = D.TitlePx(Id);
		const int32 Top = T > 0 ? F : F + PersonalUISizes::CssPx(3.f, D.GetStep());
		return FIntPoint(R.Width() / 2, (Top + D.MoveBottomPx(Id)) / 2);
	}

	/** Quick-show held for a scope, as the player holds Left Control to move or resize a window. */
	struct FHoldQuickShow
	{
		FPersonalUIDesk& Desk;
		const bool bBefore;
		explicit FHoldQuickShow(FPersonalUIDesk& InDesk) : Desk(InDesk), bBefore(InDesk.Options.bQuickShow) { Desk.Options.bQuickShow = true; }
		~FHoldQuickShow() { Desk.Options.bQuickShow = bBefore; }
	};

	/** Moves a window's top left to a point, without snapping (Shift held), with Quick-show held for the drag. */
	bool PlaceAt(FPersonalUIDesk& D, const FString& Id, FIntPoint At)
	{
		const FHoldQuickShow Hold(D);
		if (!D.BeginDrag(Id, EPersonalUIZone::Move))
		{
			return false;
		}
		D.DragTo(At - D.Rect(Id).Min, true);
		D.EndDrag();
		return true;
	}

	/** Drags a zone by a delta and keeps the result, with Quick-show held for the drag. */
	bool Drag(FPersonalUIDesk& D, const FString& Id, EPersonalUIZone Zone, FIntPoint Delta, bool bShift = false)
	{
		const FHoldQuickShow Hold(D);
		if (!D.BeginDrag(Id, Zone))
		{
			return false;
		}
		D.DragTo(Delta, bShift);
		D.EndDrag();
		return true;
	}

	FString RectText(const FIntRect& R)
	{
		return FString::Printf(TEXT("(%d,%d)-(%d,%d)"), R.Min.X, R.Min.Y, R.Max.X, R.Max.Y);
	}

	/** The save file of the test, never the developer's. */
	struct FSaveFixture
	{
		FString Path;
		explicit FSaveFixture(const TCHAR* Name)
		{
			Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIWindows") / Name;
			IFileManager::Get().Delete(*Path, false, true, true);
			PersonalUIWindows::SetSavePathForTests(Path);
		}
		~FSaveFixture()
		{
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
		}
	};

	struct FScaleFixture
	{
		~FScaleFixture()
		{
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
		}
	};

	// --- Pictures ---------------------------------------------------------------------------------------------------------

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[Y * W + X]; }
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

	const FSlateColorBrush& Ground()
	{
		static const FSlateColorBrush Brush(FLinearColor(FColor(0x30, 0x30, 0x34)));
		return Brush;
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

	struct FDiff
	{
		double Mean = 0;
		double Share = 0;
		FIntPoint Offset = FIntPoint::ZeroValue;
	};

	/** Mean difference and the share of pixels differing by more than 24, with the reference moved by up to Search pixels. */
	FDiff Compare(const FPicture& A, const FPicture& Ref, const FIntRect& AreaA, const FIntRect& AreaRef, int32 Search)
	{
		FDiff Best;
		Best.Mean = 1e9;
		for (int32 OY = -Search; OY <= Search; ++OY)
		{
			for (int32 OX = -Search; OX <= Search; ++OX)
			{
				double Sum = 0;
				int64 Count = 0, Over = 0;
				for (int32 Y = 0; Y < AreaA.Height(); ++Y)
				{
					for (int32 X = 0; X < AreaA.Width(); ++X)
					{
						const int32 AX = AreaA.Min.X + X, AY = AreaA.Min.Y + Y;
						const int32 RX = AreaRef.Min.X + X + OX, RY = AreaRef.Min.Y + Y + OY;
						if (AX < 0 || AY < 0 || AX >= A.W || AY >= A.H || RX < 0 || RY < 0 || RX >= Ref.W || RY >= Ref.H)
						{
							continue;
						}
						const FColor C = A.At(AX, AY), D = Ref.At(RX, RY);
						const int32 DR = FMath::Abs(C.R - D.R), DG = FMath::Abs(C.G - D.G), DB = FMath::Abs(C.B - D.B);
						Sum += (DR + DG + DB) / 3.0;
						++Count;
						Over += FMath::Max3(DR, DG, DB) > 24 ? 1 : 0;
					}
				}
				const double Mean = Count ? Sum / Count : 1e9;
				if (Mean < Best.Mean)
				{
					Best.Mean = Mean;
					Best.Share = Count ? double(Over) / Count : 1.0;
					Best.Offset = FIntPoint(OX, OY);
				}
			}
		}
		return Best;
	}

	// --- Hit testing as Slate does it (no renderer needed) ------------------------------------------------------------------

	/** A root painted into a virtual window with Slate's hit-test grid: hover, clicks and cursors go where this grid says. */
	struct FHitScene
	{
		TSharedRef<SVirtualWindow> Window;
		FHittestGrid Grid;
		FIntPoint Size;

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

		/** Root to leaf, as Slate's LocateWindowUnderMouse gives it (the pixel's middle). */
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

		/**
		 * A left press at a point, routed as Slate routes it: the preview down the path (root to leaf), then the press up it (leaf
		 * to root) until a widget takes it. Returns the widget that took it (null: none). Then the release, to the same widget.
		 */
		TSharedPtr<SWidget> Press(FIntPoint P)
		{
			// Slate hit-tests against the last frame painted: paint the desk as it is now first.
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
				LastHandler->Widget->OnMouseButtonUp(LastHandler->Geometry, Event(P, EKeys::LeftMouseButton));
				LastHandler.Reset();
			}
		}

		/** The cursor at a point, as Slate asks for it: leaf to root, the first widget that answers. */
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

		TOptional<FWidgetAndPointer> LastHandler;
	};

	/** The ids in the desk widget's arranged order (back to front). */
	TArray<FString> ArrangedIds()
	{
		const TSharedRef<SPersonalUIWindowDesk> Desk = PersonalUIWindows::DeskWidget();
		FArrangedChildren Arranged(EVisibility::Visible);
		Desk->ArrangeChildren(Desk->GetPaintSpaceGeometry(), Arranged);
		TArray<FString> Ids;
		for (int32 I = 0; I < Arranged.Num(); ++I)
		{
			Ids.Add(StaticCastSharedRef<SPersonalUIFrameWindow>(Arranged[I].Widget)->GetId());
		}
		return Ids;
	}

	void OpenTest(const TCHAR* Id)
	{
		PersonalUIWindows::Open(*PersonalUIFrameTest::FindSpec(Id), PersonalUIFrameTest::MakeBody(Id));
	}

	/** A fresh real desk on a screen of 1100 by 640 css px at a step, every test window closed and forgotten. */
	FIntPoint FreshDesk(int32 Step)
	{
		PersonalUIScale::SetTestStep(Step);
		PersonalUIWindows::CloseAll();
		for (const FPersonalUIWindowSpec& Each : PersonalUIFrameTest::Specs())
		{
			PersonalUIWindows::Forget(Each.Id);
		}
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.Options = FPersonalUIDeskOptions();
		const FIntPoint Screen(Css(1100.f, Step), Css(640.f, Step));
		D.SetScreen(Screen, Step);
		return Screen;
	}

	FString OrderText(const TArray<FString>& Ids)
	{
		return FString::Join(Ids, TEXT(", "));
	}
}

// ---------------------------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowFrameMoveResizeTest, "ACE.Personal.UI.WindowFrame.MoveResize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowFrameMoveResizeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWindowFrameTests;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		FPersonalUIDesk D = MakeDesk(FIntPoint(2560, 1440), Step, {TEXT("TestFixed"), TEXT("TestSlots"), TEXT("TestChat"), TEXT("TestFull")});
		D.Options.bSnap = false;

		// The UI lock, as the plugin windows follow it (2026-11-26). Locked and no Quick-show (Left Control): nothing moves or
		// resizes: no point of any window gives a move or resize zone (so no such cursor shows), and no drag starts.
		{
			D.Options.bQuickShow = false;
			D.Options.bUiLocked = true;
			const FString Lock = At + TEXT(", UI locked");
			for (const TCHAR* Id : {TEXT("TestFixed"), TEXT("TestSlots"), TEXT("TestChat"), TEXT("TestFull")})
			{
				const FIntPoint Size = D.Rect(Id).Size();
				bool bNone = true;
				// Every pixel of the top 80 and bottom 30 rows and of the left and right 30 columns; every seventh in the middle.
				for (int32 Y = 0; Y < Size.Y; ++Y)
				{
					for (int32 X = 0; X < Size.X; X += (Y < 80 || Y >= Size.Y - 30 || X < 30 || X >= Size.X - 37 ? 1 : 7))
					{
						const EPersonalUIZone Zone = D.ZoneAt(Id, FIntPoint(X, Y));
						bNone &= Zone == EPersonalUIZone::None || Zone == EPersonalUIZone::Body;
					}
				}
				TestTrue(FString::Printf(TEXT("%s, no Ctrl: no move or resize zone anywhere on %s"), *Lock, Id), bNone);
				TestFalse(FString::Printf(TEXT("%s, no Ctrl: %s cannot be moved or resized"), *Lock, Id), D.CanManipulate(Id));
				for (const EPersonalUIZone Zone : {EPersonalUIZone::Move, EPersonalUIZone::Left, EPersonalUIZone::Top, EPersonalUIZone::Right, EPersonalUIZone::Bottom,
					EPersonalUIZone::TopLeft, EPersonalUIZone::TopRight, EPersonalUIZone::BottomLeft, EPersonalUIZone::BottomRight})
				{
					const FIntRect Before = D.Rect(Id);
					TestFalse(FString::Printf(TEXT("%s, no Ctrl: no drag of %s starts (zone %d)"), *Lock, Id, int32(Zone)), D.BeginDrag(Id, Zone));
					TestEqual(FString::Printf(TEXT("%s, no Ctrl: %s stays (zone %d)"), *Lock, Id, int32(Zone)), D.Rect(Id), Before);
				}
			}
			D.Options.bQuickShow = true;
			TestTrue(Lock + TEXT(", Ctrl held: TestFixed can be moved"), D.CanManipulate(TEXT("TestFixed")));
			TestEqual(Lock + TEXT(", Ctrl held: the title bar moves"), D.ZoneAt(TEXT("TestFixed"), MovePoint(D, TEXT("TestFixed"))), EPersonalUIZone::Move);
			const FIntRect Before = D.Rect(TEXT("TestChat"));
			TestTrue(Lock + TEXT(", Ctrl held: TestChat resizes"), D.BeginDrag(TEXT("TestChat"), EPersonalUIZone::BottomRight));
			D.DragTo(FIntPoint(9, 7), true);
			D.EndDrag();
			TestEqual(Lock + TEXT(", Ctrl held: resized by the pointer"), D.Rect(TEXT("TestChat")).Max, Before.Max + FIntPoint(9, 7));
			TestTrue(Lock + TEXT(", Ctrl held: and back"), D.BeginDrag(TEXT("TestChat"), EPersonalUIZone::BottomRight));
			D.DragTo(FIntPoint(-9, -7), true);
			D.EndDrag();
		}
		// Unlocked: a plain drag moves and resizes, and the move and resize zones (so their cursors) are there without a key; with
		// Quick-show held as well, the same.
		for (const bool bQuickShow : {false, true})
		{
			D.Options.bUiLocked = false;
			D.Options.bQuickShow = bQuickShow;
			const FString Lock = At + (bQuickShow ? TEXT(", UI unlocked, Ctrl held") : TEXT(", UI unlocked, no Ctrl"));
			for (const TCHAR* Id : {TEXT("TestFixed"), TEXT("TestSlots"), TEXT("TestChat"), TEXT("TestFull")})
			{
				TestTrue(FString::Printf(TEXT("%s: %s can be moved"), *Lock, Id), D.CanManipulate(Id));
				TestEqual(FString::Printf(TEXT("%s: %s has its move zone"), *Lock, Id), D.ZoneAt(Id, MovePoint(D, Id)), EPersonalUIZone::Move);
				const FIntRect Before = D.Rect(Id);
				TestTrue(FString::Printf(TEXT("%s: a plain drag of %s starts"), *Lock, Id), D.BeginDrag(Id, EPersonalUIZone::Move));
				D.DragTo(FIntPoint(11, -6), true);
				D.EndDrag();
				TestEqual(FString::Printf(TEXT("%s: %s moved by the pointer"), *Lock, Id), D.Rect(Id).Min, Before.Min + FIntPoint(11, -6));
				TestTrue(FString::Printf(TEXT("%s: and %s back"), *Lock, Id), D.BeginDrag(Id, EPersonalUIZone::Move));
				D.DragTo(FIntPoint(-11, 6), true);
				D.EndDrag();
			}
			const FIntPoint ChatSize = D.Rect(TEXT("TestChat")).Size();
			TestEqual(Lock + TEXT(": TestChat's bottom right corner resizes"), D.ZoneAt(TEXT("TestChat"), ChatSize - FIntPoint(1, 1)), EPersonalUIZone::BottomRight);
			TestEqual(Lock + TEXT(": TestChat's left edge resizes"), D.ZoneAt(TEXT("TestChat"), FIntPoint(0, ChatSize.Y / 2)), EPersonalUIZone::Left);
			const FIntRect Before = D.Rect(TEXT("TestChat"));
			TestTrue(Lock + TEXT(": TestChat resizes"), D.BeginDrag(TEXT("TestChat"), EPersonalUIZone::BottomRight));
			D.DragTo(FIntPoint(9, 7), true);
			D.EndDrag();
			TestEqual(Lock + TEXT(": resized by the pointer"), D.Rect(TEXT("TestChat")).Max, Before.Max + FIntPoint(9, 7));
			TestTrue(Lock + TEXT(": and back"), D.BeginDrag(TEXT("TestChat"), EPersonalUIZone::BottomRight));
			D.DragTo(FIntPoint(-9, -7), true);
			D.EndDrag();
			// What a window does not allow stays so: a fixed window has no resize edge.
			TestFalse(Lock + TEXT(": TestFixed still does not resize"), D.BeginDrag(TEXT("TestFixed"), EPersonalUIZone::Right));
		}
		{
			// The lock switched on during a plain drag: the frame window ends the drag (CanManipulate turns false); the desk keeps
			// the place, and no new drag starts.
			D.Options.bUiLocked = false;
			D.Options.bQuickShow = false;
			const FIntRect Before = D.Rect(TEXT("TestFixed"));
			TestTrue(At + TEXT(": UI unlocked: a plain drag starts"), D.BeginDrag(TEXT("TestFixed"), EPersonalUIZone::Move));
			D.DragTo(FIntPoint(12, 8), true);
			D.Options.bUiLocked = true;
			TestFalse(At + TEXT(": the UI locked during the drag: no longer movable"), D.CanManipulate(TEXT("TestFixed")));
			D.EndDrag();
			TestEqual(At + TEXT(": the UI locked during the drag: it ends where it was"), D.Rect(TEXT("TestFixed")).Min, Before.Min + FIntPoint(12, 8));
			TestFalse(At + TEXT(": the UI locked: no new drag starts"), D.BeginDrag(TEXT("TestFixed"), EPersonalUIZone::Move));
			TestEqual(At + TEXT(": the UI locked: the title bar takes no move"), D.ZoneAt(TEXT("TestFixed"), MovePoint(D, TEXT("TestFixed"))), EPersonalUIZone::None);
			// Unlocked during a press that started nothing: the next press moves it.
			D.Options.bUiLocked = false;
			TestTrue(At + TEXT(": the UI unlocked again: a plain drag starts"), D.BeginDrag(TEXT("TestFixed"), EPersonalUIZone::Move));
			D.DragTo(FIntPoint(-12, -8), true);
			D.EndDrag();
			TestEqual(At + TEXT(": and back where it was"), D.Rect(TEXT("TestFixed")).Min, Before.Min);
		}
		D.Options.bUiLocked = true;
		{
			// Letting go of Ctrl during a drag: the frame window ends the drag (CanManipulate turns false); the desk keeps the place.
			D.Options.bQuickShow = true;
			const FIntRect Before = D.Rect(TEXT("TestFixed"));
			TestTrue(At + TEXT(": a drag starts with Ctrl held"), D.BeginDrag(TEXT("TestFixed"), EPersonalUIZone::Move));
			D.DragTo(FIntPoint(12, 8), true);
			D.Options.bQuickShow = false;
			TestFalse(At + TEXT(": Ctrl let go during the drag: no longer movable"), D.CanManipulate(TEXT("TestFixed")));
			D.EndDrag();
			TestEqual(At + TEXT(": the drag ends where it was"), D.Rect(TEXT("TestFixed")).Min, Before.Min + FIntPoint(12, 8));
			TestFalse(At + TEXT(": and no new drag starts"), D.BeginDrag(TEXT("TestFixed"), EPersonalUIZone::Move));
			D.Options.bQuickShow = true;
			Drag(D, TEXT("TestFixed"), EPersonalUIZone::Move, FIntPoint(-12, -8), true);
		}

		// From here on the UI is locked and Quick-show is held. Moving by the title bar.
		const FIntRect R0 = D.Rect(TEXT("TestFixed"));
		TestEqual(At + TEXT(": the title bar moves"), D.ZoneAt(TEXT("TestFixed"), MovePoint(D, TEXT("TestFixed"))), EPersonalUIZone::Move);
		TestTrue(At + TEXT(": a move starts"), Drag(D, TEXT("TestFixed"), EPersonalUIZone::Move, FIntPoint(37, -21)));
		TestEqual(At + TEXT(": moved by the pointer"), D.Rect(TEXT("TestFixed")), FIntRect(R0.Min + FIntPoint(37, -21), R0.Max + FIntPoint(37, -21)));
		TestEqual(At + TEXT(": the size stays"), D.Rect(TEXT("TestFixed")).Size(), R0.Size());

		// Zones: a fixed window has no resize edge; the body is the content's.
		const FIntPoint FixedSize = D.Rect(TEXT("TestFixed")).Size();
		TestEqual(At + TEXT(": TestFixed's right edge does nothing"), D.ZoneAt(TEXT("TestFixed"), FIntPoint(FixedSize.X - 1, FixedSize.Y / 2)), EPersonalUIZone::None);
		TestEqual(At + TEXT(": TestFixed's bottom edge does nothing"), D.ZoneAt(TEXT("TestFixed"), FIntPoint(FixedSize.X / 2, FixedSize.Y - 1)), EPersonalUIZone::None);
		TestEqual(At + TEXT(": TestFixed's body"), D.ZoneAt(TEXT("TestFixed"), FixedSize / 2 + FIntPoint(0, D.TitlePx(TEXT("TestFixed")) / 2)), EPersonalUIZone::Body);
		TestFalse(At + TEXT(": TestFixed does not resize"), D.BeginDrag(TEXT("TestFixed"), EPersonalUIZone::Right));
		TestFalse(At + TEXT(": the body does not move the window"), D.BeginDrag(TEXT("TestFixed"), EPersonalUIZone::Body));

		// TestChat: no title bar. The top line and 3 css px inside it resize; under that a band as tall as the thin title bar
		// moves the window; under the band is the body. Every corner.
		const FIntPoint ChatSize = D.Rect(TEXT("TestChat")).Size();
		const int32 ChatF = D.FramePx(TEXT("TestChat"));
		const int32 ResizeBand = ChatF + Css(3.f, Step);
		const int32 MoveEnd = ResizeBand + PersonalUISizes::Px(ESize::TitleBarHeight, Step);
		TestEqual(At + TEXT(": TestChat's move band ends a title bar under the resize band"), D.MoveBottomPx(TEXT("TestChat")), MoveEnd);
		{
			bool bTop = true, bMove = true;
			for (int32 Y = 0; Y < ResizeBand; ++Y)
			{
				bTop &= D.ZoneAt(TEXT("TestChat"), FIntPoint(ChatSize.X / 2, Y)) == EPersonalUIZone::Top;
			}
			for (int32 Y = ResizeBand; Y < MoveEnd; ++Y)
			{
				bMove &= D.ZoneAt(TEXT("TestChat"), FIntPoint(ChatSize.X / 2, Y)) == EPersonalUIZone::Move;
			}
			TestTrue(At + FString::Printf(TEXT(": TestChat's top line and 3 css px inside it resize (0 to %d px)"), ResizeBand), bTop);
			TestTrue(At + FString::Printf(TEXT(": TestChat's move band moves (%d to %d px)"), ResizeBand, MoveEnd), bMove);
			TestEqual(At + TEXT(": TestChat's body under the move band"), D.ZoneAt(TEXT("TestChat"), FIntPoint(ChatSize.X / 2, MoveEnd)), EPersonalUIZone::Body);
			TestEqual(At + TEXT(": the move band's left end resizes left"), D.ZoneAt(TEXT("TestChat"), FIntPoint(1, MoveEnd - 1)), EPersonalUIZone::Left);
			TestEqual(At + TEXT(": the move band's right end resizes right"), D.ZoneAt(TEXT("TestChat"), FIntPoint(ChatSize.X - 2, MoveEnd - 1)), EPersonalUIZone::Right);
			// A title bar's top edge keeps its band on the frame line only (TestSlots).
			const FIntPoint SlotsSize = D.Rect(TEXT("TestSlots")).Size();
			const int32 SlotsF = D.FramePx(TEXT("TestSlots"));
			TestEqual(At + TEXT(": TestSlots' top frame line resizes"), D.ZoneAt(TEXT("TestSlots"), FIntPoint(SlotsSize.X / 2, SlotsF - 1)), EPersonalUIZone::Top);
			TestEqual(At + TEXT(": TestSlots' title bar moves"), D.ZoneAt(TEXT("TestSlots"), FIntPoint(SlotsSize.X / 2, SlotsF)), EPersonalUIZone::Move);
		}
		{
			// The band moves the window (UI locked, Ctrl held). Locked without Quick-show it is the content's; unlocked it moves the
			// window without a key.
			const FIntRect C0 = D.Rect(TEXT("TestChat"));
			TestEqual(At + TEXT(": a move by the band"), D.ZoneAt(TEXT("TestChat"), MovePoint(D, TEXT("TestChat"))), EPersonalUIZone::Move);
			TestTrue(At + TEXT(": the move starts"), Drag(D, TEXT("TestChat"), EPersonalUIZone::Move, FIntPoint(-11, 13)));
			TestEqual(At + TEXT(": moved by the band"), D.Rect(TEXT("TestChat")).Min, C0.Min + FIntPoint(-11, 13));
			D.Options.bQuickShow = false;
			TestEqual(At + TEXT(": UI locked, no Ctrl: the band takes no move"), D.ZoneAt(TEXT("TestChat"), MovePoint(D, TEXT("TestChat"))), EPersonalUIZone::Body);
			D.Options.bUiLocked = false;
			TestEqual(At + TEXT(": UI unlocked, no Ctrl: the band moves"), D.ZoneAt(TEXT("TestChat"), MovePoint(D, TEXT("TestChat"))), EPersonalUIZone::Move);
			D.Options.bUiLocked = true;
			D.Options.bQuickShow = true;
		}
		TestEqual(At + TEXT(": TestChat's top left corner"), D.ZoneAt(TEXT("TestChat"), FIntPoint(0, 0)), EPersonalUIZone::TopLeft);
		TestEqual(At + TEXT(": TestChat's bottom right corner"), D.ZoneAt(TEXT("TestChat"), ChatSize - FIntPoint(1, 1)), EPersonalUIZone::BottomRight);
		TestEqual(At + TEXT(": TestChat's left edge"), D.ZoneAt(TEXT("TestChat"), FIntPoint(0, ChatSize.Y / 2)), EPersonalUIZone::Left);

		// TestFull: the bottom edge only.
		const FIntPoint FullSize = D.Rect(TEXT("TestFull")).Size();
		TestEqual(At + TEXT(": TestFull's bottom edge"), D.ZoneAt(TEXT("TestFull"), FIntPoint(FullSize.X / 2, FullSize.Y - 1)), EPersonalUIZone::Bottom);
		TestEqual(At + TEXT(": TestFull's bottom right corner is its bottom edge"), D.ZoneAt(TEXT("TestFull"), FullSize - FIntPoint(1, 1)), EPersonalUIZone::Bottom);
		TestEqual(At + TEXT(": TestFull's right edge does nothing"), D.ZoneAt(TEXT("TestFull"), FIntPoint(FullSize.X - 1, FullSize.Y / 2)), EPersonalUIZone::None);
		TestFalse(At + TEXT(": TestFull does not resize to the right"), D.BeginDrag(TEXT("TestFull"), EPersonalUIZone::Right));
		{
			const FIntRect S = D.Rect(TEXT("TestFull"));
			TestTrue(At + TEXT(": TestFull resizes down"), D.BeginDrag(TEXT("TestFull"), EPersonalUIZone::Bottom));
			D.DragTo(FIntPoint(50, Css(100.f, Step)), false);
			TestEqual(At + TEXT(": TestFull 100 css px taller"), D.InsidePx(TEXT("TestFull")), FIntPoint(Css(360.f, Step), Css(300.f, Step)));
			TestEqual(At + TEXT(": TestFull's top left stays"), D.Rect(TEXT("TestFull")).Min, S.Min);
			D.DragTo(FIntPoint(0, 5000), false);
			TestEqual(At + TEXT(": TestFull at most 480 css px"), D.InsidePx(TEXT("TestFull")).Y, Css(480.f, Step));
			D.DragTo(FIntPoint(0, -5000), false);
			TestEqual(At + TEXT(": TestFull at least 120 css px"), D.InsidePx(TEXT("TestFull")).Y, Css(120.f, Step));
			D.EndDrag();
			TestEqual(At + TEXT(": TestFull keeps its width"), D.InsidePx(TEXT("TestFull")).X, Css(360.f, Step));
			TestTrue(At + TEXT(": TestFull's height is saved in css px"), FMath::IsNearlyEqual(D.FindSaved(TEXT("TestFull"))->InsideCss.Y, Css(120.f, Step) * 100.0 / Step, 0.01));
		}

		// TestSlots: whole slots only, 4 by 1 to 12 by 12, the opposite edge stays.
		{
			const int32 SlotPx = PersonalUISizes::Px(ESize::ItemSlot, Step);
			const FIntPoint Base(Css(16.f, Step), Css(40.f, Step));
			const FIntRect S = D.Rect(TEXT("TestSlots"));
			TestEqual(At + TEXT(": TestSlots opens at 6 by 3"), D.InsidePx(TEXT("TestSlots")), Base + FIntPoint(6 * SlotPx, 3 * SlotPx));
			bool bWhole = true, bInRange = true, bLeftStays = true;
			TestTrue(At + TEXT(": TestSlots resizes to the right"), D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Right));
			for (int32 Dx = -1000; Dx <= 1000; Dx += 7)
			{
				D.DragTo(FIntPoint(Dx, 0), false);
				const int32 Grid = D.InsidePx(TEXT("TestSlots")).X - Base.X;
				bWhole &= Grid % SlotPx == 0;
				bInRange &= Grid / SlotPx >= 4 && Grid / SlotPx <= 12;
				bLeftStays &= D.Rect(TEXT("TestSlots")).Min.X == S.Min.X;
			}
			D.DragTo(FIntPoint(SlotPx + SlotPx / 4, 0), false);
			TestEqual(At + TEXT(": a slot and a quarter more is one slot more"), (D.InsidePx(TEXT("TestSlots")).X - Base.X) / SlotPx, 7);
			D.DragTo(FIntPoint(SlotPx + 3 * SlotPx / 4, 0), false);
			TestEqual(At + TEXT(": a slot and three quarters more is two slots more"), (D.InsidePx(TEXT("TestSlots")).X - Base.X) / SlotPx, 8);
			D.EndDrag();
			TestTrue(At + TEXT(": the width is always whole slots"), bWhole);
			TestTrue(At + TEXT(": 4 to 12 slots across"), bInRange);
			TestTrue(At + TEXT(": the left edge stays while the right edge moves"), bLeftStays);
			TestEqual(At + TEXT(": saved as 8 by 3 slots"), D.FindSaved(TEXT("TestSlots"))->Steps, FIntPoint(8, 3));

			const FIntRect S2 = D.Rect(TEXT("TestSlots"));
			TestTrue(At + TEXT(": TestSlots resizes to the left"), Drag(D, TEXT("TestSlots"), EPersonalUIZone::Left, FIntPoint(5000, 0)));
			TestEqual(At + TEXT(": at least 4 slots across"), D.InsidePx(TEXT("TestSlots")).X, Base.X + 4 * SlotPx);
			TestEqual(At + TEXT(": the right edge stays while the left edge moves"), D.Rect(TEXT("TestSlots")).Max.X, S2.Max.X);
			TestTrue(At + TEXT(": TestSlots resizes down"), Drag(D, TEXT("TestSlots"), EPersonalUIZone::Bottom, FIntPoint(0, 5000)));
			TestEqual(At + TEXT(": at most 12 rows"), D.InsidePx(TEXT("TestSlots")).Y, Base.Y + 12 * SlotPx);
			TestTrue(At + TEXT(": TestSlots resizes up"), Drag(D, TEXT("TestSlots"), EPersonalUIZone::Top, FIntPoint(0, 5000)));
			TestEqual(At + TEXT(": at least 1 row"), D.InsidePx(TEXT("TestSlots")).Y, Base.Y + SlotPx);
			// From the screen's top left, so 12 by 12 fits on 2560x1440 at every step.
			PlaceAt(D, TEXT("TestSlots"), FIntPoint(0, 0));
			TestTrue(At + TEXT(": TestSlots resizes by its bottom right corner"), Drag(D, TEXT("TestSlots"), EPersonalUIZone::BottomRight, FIntPoint(5000, 5000)));
			TestEqual(At + TEXT(": at most 12 by 12"), D.InsidePx(TEXT("TestSlots")), Base + FIntPoint(12 * SlotPx, 12 * SlotPx));
			TestTrue(At + TEXT(": TestSlots back to its smallest"), Drag(D, TEXT("TestSlots"), EPersonalUIZone::TopLeft, FIntPoint(5000, 5000)));
			TestEqual(At + TEXT(": at least 4 by 1"), D.InsidePx(TEXT("TestSlots")), Base + FIntPoint(4 * SlotPx, 1 * SlotPx));
		}

		// TestChat: free size, at least 240 by 120 css px; the opposite corner stays.
		{
			const FIntRect S = D.Rect(TEXT("TestChat"));
			TestTrue(At + TEXT(": TestChat resizes by its top left corner"), Drag(D, TEXT("TestChat"), EPersonalUIZone::TopLeft, FIntPoint(5000, 5000)));
			TestEqual(At + TEXT(": TestChat at least 240 by 120 css px"), D.InsidePx(TEXT("TestChat")), FIntPoint(Css(240.f, Step), Css(120.f, Step)));
			TestEqual(At + TEXT(": its bottom right corner stays"), D.Rect(TEXT("TestChat")).Max, S.Max);
			TestTrue(At + TEXT(": TestChat grows"), Drag(D, TEXT("TestChat"), EPersonalUIZone::BottomRight, FIntPoint(123, 45)));
			TestEqual(At + TEXT(": by the pointer"), D.InsidePx(TEXT("TestChat")), FIntPoint(Css(240.f, Step) + 123, Css(120.f, Step) + 45));
		}
	}

	// The body fade: its stops never go backwards, and no two meet at one place with different alphas (a hard edge), at every
	// body height from 60 to 900 css px and every step.
	{
		int32 Checked = 0;
		for (const int32 Step : PersonalUITestSteps::Steps())
		{
			for (int32 HeightCss = 60; HeightCss <= 900; ++HeightCss)
			{
				const int32 H = Css(float(HeightCss), Step);
				const TArray<TPair<float, float>> Stops = SPersonalUIWindow::BodyFade(H, Step);
				bool bOk = Stops.Num() >= 2 && Stops[0].Key == 0.f && FMath::IsNearlyEqual(Stops.Last().Key, float(H));
				for (int32 I = 1; bOk && I < Stops.Num(); ++I)
				{
					const float Gap = Stops[I].Key - Stops[I - 1].Key;
					bOk = Gap >= 0.f && (Gap > 0.01f || FMath::IsNearlyEqual(Stops[I].Value, Stops[I - 1].Value, 0.001f));
				}
				// At 500 css px and over the fade is the palette's, unchanged: 58 and 170 css px.
				if (bOk && HeightCss >= 500)
				{
					bOk = Stops.ContainsByPredicate([&](const TPair<float, float>& S) { return FMath::IsNearlyEqual(S.Key, 58.f * Step / 100.f, 0.01f); })
						&& Stops.ContainsByPredicate([&](const TPair<float, float>& S) { return FMath::IsNearlyEqual(S.Key, 170.f * Step / 100.f, 0.01f); });
				}
				if (!bOk)
				{
					FString Text;
					for (const TPair<float, float>& S : Stops)
					{
						Text += FString::Printf(TEXT(" %.1f:%.2f"), S.Key, S.Value);
					}
					AddError(FString::Printf(TEXT("%d%%, body %d css px (%d px): the fade's stops are out of order or meet:%s"), Step, HeightCss, H, *Text));
				}
				++Checked;
			}
		}
		AddInfo(FString::Printf(TEXT("Body fade: %d heights checked"), Checked));
	}

	// TestChat's move band on the real desk: a press over content that takes a press goes to the content; on the empty band it
	// moves the window. The cursor follows (the default over the content, the move cursor on the empty band).
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		FScaleFixture Scale;
		FSaveFixture Save(TEXT("MoveBand.json"));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		for (const int32 Step : PersonalUITestSteps::Steps())
		{
			const FString At = FString::Printf(TEXT("%d%%"), Step);
			const FIntPoint Screen = FreshDesk(Step);
			TSharedPtr<SPersonalUIButton> Tab;
			// A tab at the band's left (as the chat tabs of stage I), inside the content.
			const TSharedRef<SWidget> Content = SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(PersonalUIScale::Units(Css(24.f, Step)), PersonalUIScale::Units(Css(7.f, Step)), 0.f, 0.f)
				[
					SAssignNew(Tab, SPersonalUIButton).Text(FText::FromString(TEXT("Tab"))).bLow(true)
				];
			PersonalUIWindows::Open(Spec(TEXT("TestChat")), Content);
			FHitScene Scene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
			Scene.Paint();
			const FIntRect Chat = D.Rect(TEXT("TestChat"));
			const FIntRect TabRect = RectOf(Tab);
			const FIntPoint OnTab = TabRect.Min + TabRect.Size() / 2;
			const FIntPoint OnBand(Chat.Max.X - Css(60.f, Step), Chat.Min.Y + MovePoint(D, TEXT("TestChat")).Y);

			const FIntPoint OnCorner(Chat.Max.X - 2, Chat.Max.Y - 2);
			// UI locked, no Quick-show: no move or resize cursor anywhere on the window, and a press and drag does nothing. With
			// Quick-show held the cursors show.
			{
				D.Options.bQuickShow = false;
				D.Options.bUiLocked = true;
				const FString Lock = At + TEXT(", UI locked");
				bool bDefault = true;
				for (const FIntPoint& Point : {OnBand, FIntPoint(Chat.Min.X + 1, Chat.Min.Y + Chat.Height() / 2), FIntPoint(Chat.Max.X - 2, Chat.Max.Y - 2),
					FIntPoint(Chat.Min.X + Chat.Width() / 2, Chat.Min.Y + 1), FIntPoint(Chat.Min.X + Chat.Width() / 2, Chat.Max.Y - 2), Chat.Min + FIntPoint(1, 1)})
				{
					bDefault &= Scene.CursorAt(Point) == EMouseCursor::Default;
				}
				TestTrue(Lock + TEXT(", no Ctrl: no move or resize cursor on the band, the edges or the corners"), bDefault);
				Scene.Press(OnBand);
				TestFalse(Lock + TEXT(", no Ctrl: a press on the band starts no drag"), D.IsDragging());
				Scene.Release(OnBand);
				Scene.Press(FIntPoint(Chat.Max.X - 2, Chat.Max.Y - 2));
				TestFalse(Lock + TEXT(", no Ctrl: a press on the corner starts no drag"), D.IsDragging());
				Scene.Release(FIntPoint(Chat.Max.X - 2, Chat.Max.Y - 2));
				TestEqual(Lock + TEXT(", no Ctrl: the window stays"), D.Rect(TEXT("TestChat")), Chat);
				D.Options.bQuickShow = true;
				TestTrue(Lock + TEXT(", Ctrl held: the move cursor on the band"), Scene.CursorAt(OnBand) == EMouseCursor::CardinalCross);
				TestTrue(Lock + TEXT(", Ctrl held: the resize cursor on the bottom right corner"), Scene.CursorAt(OnCorner) == EMouseCursor::ResizeSouthEast);
			}
			// UI unlocked, no Quick-show: the move and resize cursors show without a key, and a plain press starts the drag.
			{
				D.Options.bQuickShow = false;
				D.Options.bUiLocked = false;
				const FString Lock = At + TEXT(", UI unlocked, no Ctrl");
				TestTrue(Lock + TEXT(": the move cursor on the band"), Scene.CursorAt(OnBand) == EMouseCursor::CardinalCross);
				TestTrue(Lock + TEXT(": the resize cursor on the bottom right corner"), Scene.CursorAt(OnCorner) == EMouseCursor::ResizeSouthEast);
				TestTrue(Lock + TEXT(": the resize cursor on the left edge"), Scene.CursorAt(FIntPoint(Chat.Min.X + 1, Chat.Min.Y + Chat.Height() / 2)) == EMouseCursor::ResizeLeftRight);
				Scene.Press(OnBand);
				TestTrue(Lock + TEXT(": a press on the band starts a move"), D.GetDragging() == TEXT("TestChat") && D.GetDragZone() == EPersonalUIZone::Move);
				Scene.Release(OnBand);
				TestFalse(Lock + TEXT(": the move ends on the release"), D.IsDragging());
				Scene.Press(OnCorner);
				TestTrue(Lock + TEXT(": a press on the corner starts a resize"), D.GetDragging() == TEXT("TestChat") && D.GetDragZone() == EPersonalUIZone::BottomRight);
				Scene.Release(OnCorner);
				TestEqual(Lock + TEXT(": a press and release in place leaves the window as it was"), D.Rect(TEXT("TestChat")), Chat);
				// The tab in the band keeps its press here too.
				const TSharedPtr<SWidget> Took = Scene.Press(OnTab);
				TestTrue(Lock + TEXT(": a press on the tab goes to the tab"), Took.Get() == Tab.Get() && !D.IsDragging());
				Scene.Release(OnTab);
			}
			D.Options.bUiLocked = true;
			D.Options.bQuickShow = true;
			// From here the UI is locked and Quick-show is held.
			TestTrue(At + FString::Printf(TEXT(": the tab %s lies in the move band"), *RectText(TabRect)),
				D.ZoneAt(TEXT("TestChat"), OnTab - Chat.Min) == EPersonalUIZone::Move);
			TestEqual(At + TEXT(": the empty band is the move band"), D.ZoneAt(TEXT("TestChat"), OnBand - Chat.Min), EPersonalUIZone::Move);

			const TSharedPtr<SWidget> TookTab = Scene.Press(OnTab);
			TestTrue(At + TEXT(": a press on the tab goes to the tab"), TookTab.Get() == Tab.Get());
			TestFalse(At + TEXT(": and does not move the window"), D.IsDragging());
			Scene.Release(OnTab);
			TestTrue(At + TEXT(": the cursor over the tab is the default"), Scene.CursorAt(OnTab) == EMouseCursor::Default);
			TestTrue(At + TEXT(": the cursor on the empty band is the move cursor"), Scene.CursorAt(OnBand) == EMouseCursor::CardinalCross);

			const TSharedPtr<SWidget> TookBand = Scene.Press(OnBand);
			TestTrue(At + TEXT(": a press on the empty band goes to the window"), TookBand && TookBand->GetTag() == SPersonalUIFrameWindow::WindowTag);
			TestEqual(At + TEXT(": and moves it"), D.GetDragging(), FString(TEXT("TestChat")));
			Scene.Release(OnBand);
			TestFalse(At + TEXT(": the drag ends on the release"), D.IsDragging());
			PersonalUIWindows::CloseAll();
		}
	}
	else
	{
		AddError(TEXT("Slate has no renderer: the move band's presses cannot be routed."));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowFrameClampTest, "ACE.Personal.UI.WindowFrame.Clamp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowFrameClampTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWindowFrameTests;
	const TArray<FIntPoint> Screens = {FIntPoint(1280, 720), FIntPoint(1920, 1080), FIntPoint(3440, 1440)};
	const TArray<FIntPoint> Throws = {FIntPoint(9000, 9000), FIntPoint(-9000, -9000), FIntPoint(9000, -9000), FIntPoint(-9000, 9000)};
	int32 Checked = 0;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		for (const FIntPoint& Screen : Screens)
		{
			for (const bool bKeep : {true, false})
			{
				const FString At = FString::Printf(TEXT("%d%% on %dx%d, keep on screen %s"), Step, Screen.X, Screen.Y, bKeep ? TEXT("on") : TEXT("off"));
				FPersonalUIDesk D = MakeDesk(Screen, Step, {TEXT("TestFixed"), TEXT("TestSlots"), TEXT("TestChat"), TEXT("TestFull")});
				D.Options.bKeepOnScreen = bKeep;
				D.Options.bSnap = false;
				// A copy: a drag brings its window to the front, which changes the order.
				const TArray<FString> Ids = D.Order();
				for (const FString& Id : Ids)
				{
					for (const FIntPoint& Throw : Throws)
					{
						Drag(D, Id, EPersonalUIZone::Move, Throw, true);
						const FIntRect R = D.Rect(Id);
						const int32 Reach = FMath::Min(R.Width(), Css(48.f, Step));
						const int32 Grab = D.MoveBottomPx(Id);
						const bool bOk = bKeep
							? R.Min.X >= 0 && R.Min.Y >= 0 && R.Max.X <= Screen.X && R.Max.Y <= Screen.Y
							: R.Max.X >= Reach && R.Min.X <= Screen.X - Reach && R.Min.Y >= 0 && R.Min.Y <= Screen.Y - Grab;
						if (!bOk)
						{
							AddError(FString::Printf(TEXT("%s: %s thrown by %d,%d is at %s"), *At, *Id, Throw.X, Throw.Y, *RectText(R)));
						}
						++Checked;
					}
				}
				// Pinned or not, keeping on screen uses the whole window: the windows with Pin thrown again while pinned (Ctrl held
				// for the drag, which shows them whole), then with Ctrl let go.
				for (const TCHAR* Id : {TEXT("TestSlots"), TEXT("TestFull")})
				{
					TestTrue(FString::Printf(TEXT("%s: %s pins"), *At, Id), D.SetPinned(Id, true));
					for (const FIntPoint& Throw : Throws)
					{
						TestTrue(FString::Printf(TEXT("%s: pinned %s is thrown with Ctrl held"), *At, Id), Drag(D, Id, EPersonalUIZone::Move, Throw, true));
						D.Options.bQuickShow = false;
						const FIntRect R = D.Rect(Id);
						const int32 Reach = FMath::Min(R.Width(), Css(48.f, Step));
						const bool bOk = bKeep
							? R.Min.X >= 0 && R.Min.Y >= 0 && R.Max.X <= Screen.X && R.Max.Y <= Screen.Y
							: R.Max.X >= Reach && R.Min.X <= Screen.X - Reach && R.Min.Y >= 0 && R.Min.Y <= Screen.Y - D.MoveBottomPx(Id);
						if (!bOk)
						{
							AddError(FString::Printf(TEXT("%s: pinned %s thrown by %d,%d is at %s"), *At, Id, Throw.X, Throw.Y, *RectText(R)));
						}
						D.Options.bQuickShow = true;
						++Checked;
					}
					D.SetPinned(Id, false);
				}
				// A smaller screen and the largest step: every place is checked again.
				D.SetScreen(FIntPoint(1280, 720), 160);
				for (const FString& Id : D.Order())
				{
					const FIntRect R = D.Rect(Id);
					const int32 Reach = FMath::Min(R.Width(), Css(48.f, 160));
					const bool bOk = bKeep ? R.Min.X >= 0 && R.Min.Y >= 0 && R.Max.X <= 1280 && R.Max.Y <= 720
						: R.Max.X >= Reach && R.Min.X <= 1280 - Reach && R.Min.Y >= 0;
					TestTrue(FString::Printf(TEXT("%s, then 1280x720 at 160%%: %s %s"), *At, *Id, *RectText(R)), bOk);
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d places checked"), Checked));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowFrameSaveTest, "ACE.Personal.UI.WindowFrame.Save",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowFrameSaveTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWindowFrameTests;
	// Changed at 100% on 1920x1080, read back at 140% on 2560x1440.
	FPersonalUIDesk D1 = MakeDesk(FIntPoint(1920, 1080), 100, {TEXT("TestFixed"), TEXT("TestSlots"), TEXT("TestChat"), TEXT("TestFull")});
	PlaceAt(D1, TEXT("TestFixed"), FIntPoint(100, 200));
	PlaceAt(D1, TEXT("TestSlots"), FIntPoint(600, 100));
	Drag(D1, TEXT("TestSlots"), EPersonalUIZone::BottomRight, FIntPoint(2 * 40, 1 * 40));
	Drag(D1, TEXT("TestChat"), EPersonalUIZone::BottomRight, FIntPoint(100, 120));
	D1.SetPinned(TEXT("TestFull"), true);
	// TestChat snapped beside TestSlots (3 px off, then snapping).
	const FIntRect Slots1 = D1.Rect(TEXT("TestSlots"));
	PlaceAt(D1, TEXT("TestChat"), FIntPoint(Slots1.Max.X + 40, Slots1.Min.Y + 20));
	Drag(D1, TEXT("TestChat"), EPersonalUIZone::Move, FIntPoint(-37, -17));
	TestEqual(TEXT("100%: TestChat snapped to TestSlots' right edge"), D1.Rect(TEXT("TestChat")).Min.X, Slots1.Max.X);
	TestEqual(TEXT("100%: TestChat lined up with TestSlots' top"), D1.Rect(TEXT("TestChat")).Min.Y, Slots1.Min.Y);
	const FPersonalUIWindowSaved* Chat1 = D1.FindSaved(TEXT("TestChat"));
	TestTrue(TEXT("100%: the snapped place is remembered across"), Chat1 && Chat1->Attach[0] == EPersonalUIAttach::After && Chat1->AttachTo[0] == TEXT("TestSlots"));
	TestTrue(TEXT("100%: the snapped place is remembered down"), Chat1 && Chat1->Attach[1] == EPersonalUIAttach::AlignStart && Chat1->AttachTo[1] == TEXT("TestSlots"));

	// Through the file's text.
	FString Text;
	FJsonSerializer::Serialize(D1.ToJson(), TJsonWriterFactory<>::Create(&Text));
	TSharedPtr<FJsonObject> Json;
	TestTrue(TEXT("the saved state reads back"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) && Json.IsValid());
	AddInfo(TEXT("Saved: ") + Text);

	FPersonalUIDesk D2;
	D2.FromJson(Json);
	D2.SetScreen(FIntPoint(2560, 1440), 140);
	for (const TCHAR* Id : {TEXT("TestFixed"), TEXT("TestSlots"), TEXT("TestChat"), TEXT("TestFull")})
	{
		D2.Open(Spec(Id));
	}
	const int32 Slot140 = PersonalUISizes::Px(ESize::ItemSlot, 140);
	TestEqual(TEXT("140%: TestSlots keeps 8 by 4 slots"), D2.InsidePx(TEXT("TestSlots")), FIntPoint(Css(16.f, 140) + 8 * Slot140, Css(40.f, 140) + 4 * Slot140));
	TestEqual(TEXT("140%: TestChat keeps its size in css px"), D2.InsidePx(TEXT("TestChat")), FIntPoint(Css(500.f, 140), Css(300.f, 140)));
	TestTrue(TEXT("140%: TestFull stays pinned"), D2.IsPinned(TEXT("TestFull")));
	for (const TCHAR* Id : {TEXT("TestFixed"), TEXT("TestSlots")})
	{
		// The same share of the room left on the screen.
		const FIntRect R1 = D1.Rect(Id), R2 = D2.Rect(Id);
		const double Share1 = double(R1.Min.X) / (1920 - R1.Width()), Share2 = double(R2.Min.X) / (2560 - R2.Width());
		const double ShareY1 = double(R1.Min.Y) / (1080 - R1.Height()), ShareY2 = double(R2.Min.Y) / (1440 - R2.Height());
		TestTrue(FString::Printf(TEXT("140%%: %s keeps its place (%.4f, %.4f against %.4f, %.4f)"), Id, Share2, ShareY2, Share1, ShareY1),
			FMath::Abs(Share1 - Share2) * (2560 - R2.Width()) <= 1.0 && FMath::Abs(ShareY1 - ShareY2) * (1440 - R2.Height()) <= 1.0);
	}
	TestEqual(TEXT("140%: TestChat still meets TestSlots' right edge"), D2.Rect(TEXT("TestChat")).Min.X, D2.Rect(TEXT("TestSlots")).Max.X);
	TestEqual(TEXT("140%: TestChat still lines up with TestSlots' top"), D2.Rect(TEXT("TestChat")).Min.Y, D2.Rect(TEXT("TestSlots")).Min.Y);
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		D2.SetScreen(FIntPoint(2560, 1440), Step);
		TestEqual(FString::Printf(TEXT("%d%%: TestChat meets TestSlots"), Step), D2.Rect(TEXT("TestChat")).Min.X, D2.Rect(TEXT("TestSlots")).Max.X);
	}
	// Moving TestSlots leaves TestChat where it is (snapped windows do not move together).
	D2.SetScreen(FIntPoint(2560, 1440), 140);
	const FIntRect ChatBefore = D2.Rect(TEXT("TestChat"));
	Drag(D2, TEXT("TestSlots"), EPersonalUIZone::Move, FIntPoint(-200, 150), true);
	TestEqual(TEXT("TestChat stays when TestSlots moves"), D2.Rect(TEXT("TestChat")), ChatBefore);

	// The file: written on each change, read at the start.
	{
		FSaveFixture Save(TEXT("Save.json"));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.SetScreen(FIntPoint(1920, 1080), 100);
		D.Open(Spec(TEXT("TestFixed")));
		PlaceAt(D, TEXT("TestFixed"), FIntPoint(321, 123));
		TestTrue(TEXT("the file is written"), IFileManager::Get().FileExists(*Save.Path));
		PersonalUIWindows::SetSavePathForTests(Save.Path);
		FPersonalUIDesk& Again = PersonalUIWindows::Desk();
		Again.SetScreen(FIntPoint(1920, 1080), 100);
		Again.Open(Spec(TEXT("TestFixed")));
		TestEqual(TEXT("read back from the file"), Again.Rect(TEXT("TestFixed")).Min, FIntPoint(321, 123));
		Again.Forget(TEXT("TestFixed"));
		TestEqual(TEXT("forgotten: where it opens the first time"), Again.Rect(TEXT("TestFixed")).Min,
			FIntPoint(FMath::RoundToInt(0.30 * (1920 - Again.Rect(TEXT("TestFixed")).Width())), FMath::RoundToInt(0.25 * (1080 - Again.Rect(TEXT("TestFixed")).Height()))));
		Again.Close(TEXT("TestFixed"));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowFramePinTest, "ACE.Personal.UI.WindowFrame.Pin",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowFramePinTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWindowFrameTests;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		FPersonalUIDesk D = MakeDesk(FIntPoint(2560, 1440), Step, {TEXT("TestFixed"), TEXT("TestSlots")});
		// The UI is locked (the default) and Quick-show is not held, to start with.
		D.Options.bQuickShow = false;
		const FIntRect B0 = D.BodyRect(TEXT("TestSlots")), R0 = D.Rect(TEXT("TestSlots"));
		const FIntPoint Title = MovePoint(D, TEXT("TestSlots"));
		const FIntPoint Body = B0.Min - R0.Min + FIntPoint(5, 5);

		// Not pinned, UI locked and no Quick-show: the chrome shows, but nothing moves or resizes.
		TestTrue(At + TEXT(": not pinned, the chrome shows"), D.IsChromeShown(TEXT("TestSlots")));
		TestEqual(At + TEXT(": not pinned, no Ctrl: the title bar takes no move"), D.ZoneAt(TEXT("TestSlots"), Title), EPersonalUIZone::None);
		TestFalse(At + TEXT(": not pinned, no Ctrl: no move"), D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Move));
		TestFalse(At + TEXT(": not pinned, no Ctrl: no resize"), D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Right));

		TestTrue(At + TEXT(": TestSlots pins"), D.SetPinned(TEXT("TestSlots"), true));
		TestFalse(At + TEXT(": pinned, the chrome is hidden"), D.IsChromeShown(TEXT("TestSlots")));
		TestEqual(At + TEXT(": pinned, the body has not moved"), D.BodyRect(TEXT("TestSlots")), B0);
		TestEqual(At + TEXT(": pinned, the title bar takes no press"), D.ZoneAt(TEXT("TestSlots"), Title), EPersonalUIZone::None);
		TestEqual(At + TEXT(": pinned, the body is the content's"), D.ZoneAt(TEXT("TestSlots"), Body), EPersonalUIZone::Body);
		TestFalse(At + TEXT(": pinned, no move"), D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Move));
		TestFalse(At + TEXT(": pinned, no resize"), D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Right));

		D.Options.bQuickShow = true;
		TestTrue(At + TEXT(": Quick-show held, the chrome shows"), D.IsChromeShown(TEXT("TestSlots")));
		TestEqual(At + TEXT(": Quick-show held, the body has not moved"), D.BodyRect(TEXT("TestSlots")), B0);
		TestEqual(At + TEXT(": Quick-show held, the chrome is around the body"), D.Rect(TEXT("TestSlots")), R0);
		TestEqual(At + TEXT(": Quick-show held, the title bar moves"), D.ZoneAt(TEXT("TestSlots"), Title), EPersonalUIZone::Move);
		TestTrue(At + TEXT(": Quick-show held, it moves"), Drag(D, TEXT("TestSlots"), EPersonalUIZone::Move, FIntPoint(30, 40), true));
		TestTrue(At + TEXT(": Quick-show held, it resizes"), Drag(D, TEXT("TestSlots"), EPersonalUIZone::Bottom, FIntPoint(0, PersonalUISizes::Px(ESize::ItemSlot, Step)), true));
		const FIntRect B1 = D.BodyRect(TEXT("TestSlots"));
		TestEqual(At + TEXT(": moved with Quick-show"), B1.Min, B0.Min + FIntPoint(30, 40));
		D.Options.bQuickShow = false;
		TestFalse(At + TEXT(": Quick-show let go, the chrome hides again"), D.IsChromeShown(TEXT("TestSlots")));
		TestEqual(At + TEXT(": the body stays at its new place"), D.BodyRect(TEXT("TestSlots")), B1);
		TestTrue(At + TEXT(": TestSlots unpins"), D.SetPinned(TEXT("TestSlots"), false));
		TestEqual(At + TEXT(": unpinned, the body stays"), D.BodyRect(TEXT("TestSlots")), B1);
		TestFalse(At + TEXT(": TestFixed has no Pin"), D.SetPinned(TEXT("TestFixed"), true));

		// The UI lock (2026-11-26). Not pinned: locked, no move or resize without Quick-show; unlocked, a plain drag. With
		// Quick-show held, both, locked or not. Pinned: only with Quick-show held, locked or not.
		for (const bool bLocked : {true, false})
		{
			const FString Lock = At + (bLocked ? TEXT(", UI locked") : TEXT(", UI unlocked"));
			D.Options.bUiLocked = bLocked;
			D.Options.bQuickShow = false;
			TestEqual(Lock + TEXT(", no Ctrl, not pinned: TestSlots can be moved only when unlocked"), D.CanManipulate(TEXT("TestSlots")), !bLocked);
			TestEqual(Lock + TEXT(", no Ctrl, not pinned: the title bar's zone"), D.ZoneAt(TEXT("TestSlots"), Title), bLocked ? EPersonalUIZone::None : EPersonalUIZone::Move);
			{
				const FIntRect Before = D.Rect(TEXT("TestSlots"));
				const bool bMoves = D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Move);
				TestEqual(Lock + TEXT(", no Ctrl, not pinned: a plain move starts only when unlocked"), bMoves, !bLocked);
				if (bMoves)
				{
					D.DragTo(FIntPoint(6, 4), true);
					D.EndDrag();
					TestEqual(Lock + TEXT(", no Ctrl, not pinned: moved by the pointer"), D.Rect(TEXT("TestSlots")).Min, Before.Min + FIntPoint(6, 4));
				}
				const bool bResizes = D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Right);
				TestEqual(Lock + TEXT(", no Ctrl, not pinned: a plain resize starts only when unlocked"), bResizes, !bLocked);
				D.EndDrag();
			}
			D.Options.bQuickShow = true;
			const FIntRect Before = D.Rect(TEXT("TestFixed"));
			TestTrue(Lock + TEXT(", Ctrl held: it can be moved"), D.CanManipulate(TEXT("TestFixed")));
			TestTrue(Lock + TEXT(", Ctrl held: it moves"), D.BeginDrag(TEXT("TestFixed"), EPersonalUIZone::Move));
			D.DragTo(FIntPoint(5, 5), true);
			D.EndDrag();
			TestEqual(Lock + TEXT(", Ctrl held: moved by the pointer"), D.Rect(TEXT("TestFixed")).Min, Before.Min + FIntPoint(5, 5));

			// Pinned: nothing without Quick-show, locked or not (its chrome is hidden; there is nothing to grab).
			D.Options.bQuickShow = false;
			D.SetPinned(TEXT("TestSlots"), true);
			const FIntRect Slots = D.Rect(TEXT("TestSlots"));
			const FIntPoint SlotsSize = Slots.Size();
			TestFalse(Lock + TEXT(", no Ctrl, pinned: it cannot be moved"), D.CanManipulate(TEXT("TestSlots")));
			TestFalse(Lock + TEXT(", no Ctrl, pinned: the chrome is hidden"), D.IsChromeShown(TEXT("TestSlots")));
			TestEqual(Lock + TEXT(", no Ctrl, pinned: the title bar takes no press"), D.ZoneAt(TEXT("TestSlots"), Title), EPersonalUIZone::None);
			TestEqual(Lock + TEXT(", no Ctrl, pinned: the right edge takes no press"), D.ZoneAt(TEXT("TestSlots"), FIntPoint(SlotsSize.X - 1, SlotsSize.Y / 2)), EPersonalUIZone::None);
			TestFalse(Lock + TEXT(", no Ctrl, pinned: no move"), D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Move));
			TestFalse(Lock + TEXT(", no Ctrl, pinned: no resize"), D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Right));
			TestEqual(Lock + TEXT(", no Ctrl, pinned: it stays"), D.Rect(TEXT("TestSlots")), Slots);
			// With Quick-show held a pinned window moves and resizes, locked or not.
			D.Options.bQuickShow = true;
			TestTrue(Lock + TEXT(", Ctrl held, pinned: it can be moved"), D.CanManipulate(TEXT("TestSlots")));
			TestTrue(Lock + TEXT(", Ctrl held: the pinned window moves"), D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Move));
			D.DragTo(FIntPoint(-7, 9), true);
			D.EndDrag();
			TestEqual(Lock + TEXT(", Ctrl held: the pinned window moved by the pointer"), D.Rect(TEXT("TestSlots")).Min, Slots.Min + FIntPoint(-7, 9));
			TestTrue(Lock + TEXT(", Ctrl held: the pinned window resizes"), D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Right));
			D.EndDrag();
			// Pinning during a plain drag ends it (unlocked): the window is no longer movable without Quick-show.
			D.Options.bQuickShow = false;
			TestFalse(Lock + TEXT(", no Ctrl: the pinned window does not move"), D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Move));
			D.SetPinned(TEXT("TestSlots"), false);
			if (!bLocked)
			{
				TestTrue(Lock + TEXT(": a plain drag starts"), D.BeginDrag(TEXT("TestSlots"), EPersonalUIZone::Move));
				D.DragTo(FIntPoint(3, 3), true);
				D.SetPinned(TEXT("TestSlots"), true);
				TestFalse(Lock + TEXT(": pinned during the drag, it ends"), D.IsDragging());
				TestFalse(Lock + TEXT(": and it is no longer movable"), D.CanManipulate(TEXT("TestSlots")));
				D.SetPinned(TEXT("TestSlots"), false);
			}
		}
		D.Options.bUiLocked = true;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowFrameSnapTest, "ACE.Personal.UI.WindowFrame.Snap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowFrameSnapTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWindowFrameTests;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		const int32 Thr = Css(8.f, Step), Line = Css(2.f, Step);
		TestEqual(At + TEXT(": the snap distance is 8 css px"), MakeDesk(FIntPoint(2560, 1440), Step, {}).SnapPx(), Thr);

		// Window to window: the frames meet, then the other edges line up.
		{
			FPersonalUIDesk D = MakeDesk(FIntPoint(2560, 1440), Step, {TEXT("TestSlots"), TEXT("TestChat")});
			PlaceAt(D, TEXT("TestSlots"), FIntPoint(Css(400.f, Step), Css(200.f, Step)));
			const FIntRect S = D.Rect(TEXT("TestSlots"));
			// 60 css px lower: neither its top nor its bottom (20 css px shorter) is within 8 css px of TestSlots'.
			const int32 Lower = Css(60.f, Step);
			PlaceAt(D, TEXT("TestChat"), FIntPoint(S.Max.X + 50, S.Min.Y + Lower));
			TestTrue(At + TEXT(": TestChat moves"), D.BeginDrag(TEXT("TestChat"), EPersonalUIZone::Move));
			D.DragTo(FIntPoint(-50 + Thr, 0), false);
			const FIntRect C = D.Rect(TEXT("TestChat"));
			TestEqual(At + TEXT(": 8 css px off: the frames meet"), C.Min.X, S.Max.X);
			TestEqual(At + TEXT(": not lined up beyond 8 css px"), C.Min.Y, S.Min.Y + Lower);
			const FIntRect Guide(S.Max.X - Line / 2, FMath::Min(S.Min.Y, C.Min.Y), S.Max.X - Line / 2 + Line, FMath::Max(S.Max.Y, C.Max.Y));
			TestTrue(At + FString::Printf(TEXT(": a guide on the edge, %d px wide %s"), Line, *RectText(Guide)), D.Guides().Contains(Guide));
			D.DragTo(FIntPoint(-50 + 3, -Lower + 3), false);
			TestEqual(At + TEXT(": beside it, the tops line up"), D.Rect(TEXT("TestChat")).Min.Y, S.Min.Y);
			TestEqual(At + TEXT(": beside it, still meeting"), D.Rect(TEXT("TestChat")).Min.X, S.Max.X);
			D.DragTo(FIntPoint(-50 + Thr + 1, 0), false);
			TestEqual(At + TEXT(": 8 css px and one more: no snap"), D.Rect(TEXT("TestChat")).Min.X, S.Max.X + Thr + 1);
			TestEqual(At + TEXT(": no snap, no guide"), D.Guides().Num(), 0);
			D.DragTo(FIntPoint(-50 + 2, 0), true);
			TestEqual(At + TEXT(": Shift held: no snap"), D.Rect(TEXT("TestChat")).Min.X, S.Max.X + 2);
			TestEqual(At + TEXT(": Shift held: no guide"), D.Guides().Num(), 0);
			D.Options.bSnap = false;
			D.DragTo(FIntPoint(-50 + 2, 0), false);
			TestEqual(At + TEXT(": the setting off: no snap"), D.Rect(TEXT("TestChat")).Min.X, S.Max.X + 2);
			TestEqual(At + TEXT(": the setting off: no guide"), D.Guides().Num(), 0);
			D.Options.bSnap = true;
			// From below: the top meets the bottom, the left edges line up.
			D.DragTo(FIntPoint(S.Min.X + 4 - (S.Max.X + 50), S.Max.Y + 5 - (S.Min.Y + Lower)), false);
			TestEqual(At + TEXT(": below it, the frames meet"), D.Rect(TEXT("TestChat")).Min.Y, S.Max.Y);
			TestEqual(At + TEXT(": below it, the left edges line up"), D.Rect(TEXT("TestChat")).Min.X, S.Min.X);
			D.EndDrag();
			const FPersonalUIWindowSaved* Saved = D.FindSaved(TEXT("TestChat"));
			TestTrue(At + TEXT(": remembered: below TestSlots, lined up on the left"), Saved && Saved->Attach[1] == EPersonalUIAttach::After && Saved->Attach[0] == EPersonalUIAttach::AlignStart);

			// Resizing: the moving edge snaps too.
			PlaceAt(D, TEXT("TestChat"), FIntPoint(S.Max.X + 100, S.Min.Y));
			TestTrue(At + TEXT(": TestChat resizes by its left edge"), D.BeginDrag(TEXT("TestChat"), EPersonalUIZone::Left));
			D.DragTo(FIntPoint(-100 + Thr, 0), false);
			TestEqual(At + TEXT(": the left edge meets TestSlots"), D.Rect(TEXT("TestChat")).Min.X, S.Max.X);
			D.EndDrag();
			const int32 ScreenRight = 2560 - D.Rect(TEXT("TestChat")).Max.X;
			TestTrue(At + TEXT(": TestChat resizes by its right edge"), D.BeginDrag(TEXT("TestChat"), EPersonalUIZone::Right));
			D.DragTo(FIntPoint(ScreenRight - Thr, 0), false);
			TestEqual(At + TEXT(": the right edge meets the screen's"), D.Rect(TEXT("TestChat")).Max.X, 2560);
			D.EndDrag();
		}

		// Screen edges.
		{
			FPersonalUIDesk D = MakeDesk(FIntPoint(2560, 1440), Step, {TEXT("TestFixed")});
			PlaceAt(D, TEXT("TestFixed"), FIntPoint(Css(100.f, Step), Css(300.f, Step)));
			const FIntRect F = D.Rect(TEXT("TestFixed"));
			TestTrue(At + TEXT(": TestFixed moves"), D.BeginDrag(TEXT("TestFixed"), EPersonalUIZone::Move));
			D.DragTo(FIntPoint(-F.Min.X + Thr, 0), false);
			TestEqual(At + TEXT(": the screen's left edge"), D.Rect(TEXT("TestFixed")).Min.X, 0);
			TestTrue(At + TEXT(": a guide on the screen's left edge"), D.Guides().Contains(FIntRect(0, F.Min.Y, Line, F.Max.Y)));
			D.DragTo(FIntPoint(-F.Min.X + Thr + 1, 0), false);
			TestEqual(At + TEXT(": the screen's left edge, one more: no snap"), D.Rect(TEXT("TestFixed")).Min.X, Thr + 1);
			D.DragTo(FIntPoint(2560 - F.Max.X - Thr, 1440 - F.Max.Y - 5), false);
			TestEqual(At + TEXT(": the screen's right edge"), D.Rect(TEXT("TestFixed")).Max.X, 2560);
			TestEqual(At + TEXT(": the screen's bottom edge"), D.Rect(TEXT("TestFixed")).Max.Y, 1440);
			D.EndDrag();
		}

		// The full frame never snaps, and nothing snaps to it.
		{
			FPersonalUIDesk D = MakeDesk(FIntPoint(2560, 1440), Step, {TEXT("TestFull"), TEXT("TestChat")});
			PlaceAt(D, TEXT("TestFull"), FIntPoint(Css(100.f, Step), Css(200.f, Step)));
			const FIntRect F = D.Rect(TEXT("TestFull"));
			D.BeginDrag(TEXT("TestFull"), EPersonalUIZone::Move);
			D.DragTo(FIntPoint(-F.Min.X + 3, 0), false);
			TestEqual(At + TEXT(": TestFull does not snap to the screen"), D.Rect(TEXT("TestFull")).Min.X, 3);
			TestEqual(At + TEXT(": TestFull draws no guide"), D.Guides().Num(), 0);
			D.EndDrag();
			const FIntRect F2 = D.Rect(TEXT("TestFull"));
			PlaceAt(D, TEXT("TestChat"), FIntPoint(F2.Max.X + 50, F2.Min.Y + 10));
			D.BeginDrag(TEXT("TestChat"), EPersonalUIZone::Move);
			D.DragTo(FIntPoint(-50 + 3, 0), false);
			TestEqual(At + TEXT(": TestChat does not snap to TestFull"), D.Rect(TEXT("TestChat")).Min.X, F2.Max.X + 3);
			D.EndDrag();
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowFrameStackTest, "ACE.Personal.UI.WindowFrame.Stack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowFrameStackTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWindowFrameTests;
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		AddError(TEXT("Slate has no renderer: the windows cannot be painted into the hit-test grid."));
		return false;
	}
	FScaleFixture Scale;
	FSaveFixture Save(TEXT("Stack.json"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		const FIntPoint Screen = FreshDesk(Step);
		// Quick-show held (Left Control), so a press on a title bar can start a drag; let go for the pinned part below.
		D.Options.bQuickShow = true;
		auto P = [Step](float X, float Y) { return FIntPoint(Css(X, Step), Css(Y, Step)); };
		FHitScene Scene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);

		// Two windows: TestFixed (328 by 168 css px at 100,100) and TestChat (408 by 188 at 200,150) overlap.
		OpenTest(TEXT("TestFixed"));
		OpenTest(TEXT("TestChat"));
		PlaceAt(D, TEXT("TestFixed"), P(100.f, 100.f));
		PlaceAt(D, TEXT("TestChat"), P(200.f, 150.f));
		const FIntPoint Overlap2 = P(250.f, 230.f), FixedOnly = P(120.f, 240.f), ChatOnly = P(585.f, 300.f);
		Scene.Paint();
		TestEqual(At + TEXT(": two windows, arranged in the desk's order"), OrderText(ArrangedIds()), OrderText(D.Order()));
		TestEqual(At + TEXT(": two windows, TestChat (placed last) in front"), D.Order().Last(), FString(TEXT("TestChat")));
		TestEqual(At + TEXT(": two windows, the overlap hits TestChat"), Scene.WindowAt(Overlap2), FString(TEXT("TestChat")));
		TestEqual(At + TEXT(": TestFixed alone hits TestFixed"), Scene.WindowAt(FixedOnly), FString(TEXT("TestFixed")));
		Scene.Press(FixedOnly);
		Scene.Release(FixedOnly);
		Scene.Paint();
		TestEqual(At + TEXT(": a press on TestFixed behind brings it to the front"), D.Order().Last(), FString(TEXT("TestFixed")));
		TestEqual(At + TEXT(": arranged in the new order"), OrderText(ArrangedIds()), FString(TEXT("TestChat, TestFixed")));
		TestEqual(At + TEXT(": the overlap now hits TestFixed"), Scene.WindowAt(Overlap2), FString(TEXT("TestFixed")));
		Scene.Paint();
		TestEqual(At + TEXT(": TestFixed stays in front"), Scene.WindowAt(Overlap2), FString(TEXT("TestFixed")));
		{
			// The cursor follows the window in front: over the overlap, TestChat's move band under TestFixed's body is no move.
			const FIntRect Chat = D.Rect(TEXT("TestChat"));
			const FIntPoint ChatBandUnderFixed(Chat.Min.X + Css(40.f, Step), Chat.Min.Y + MovePoint(D, TEXT("TestChat")).Y);
			TestEqual(At + TEXT(": TestChat's move band under TestFixed is TestFixed's"), Scene.WindowAt(ChatBandUnderFixed), FString(TEXT("TestFixed")));
			TestTrue(At + TEXT(": no move cursor there"), Scene.CursorAt(ChatBandUnderFixed) != EMouseCursor::CardinalCross);
		}

		// Three windows: TestSlots (264 by 208 at 300,120) over both.
		OpenTest(TEXT("TestSlots"));
		PlaceAt(D, TEXT("TestSlots"), P(300.f, 120.f));
		const FIntPoint Overlap3 = P(360.f, 230.f), SlotsTitle = P(480.f, 140.f);
		Scene.Press(ChatOnly);
		Scene.Release(ChatOnly);
		Scene.Press(FixedOnly);
		Scene.Release(FixedOnly);
		Scene.Press(SlotsTitle);
		Scene.Release(SlotsTitle);
		Scene.Paint();
		TestEqual(At + TEXT(": three windows, in the press order"), OrderText(D.Order()), FString(TEXT("TestChat, TestFixed, TestSlots")));
		TestEqual(At + TEXT(": three windows, arranged in the press order"), OrderText(ArrangedIds()), OrderText(D.Order()));
		TestEqual(At + TEXT(": the three-way overlap hits TestSlots"), Scene.WindowAt(Overlap3), FString(TEXT("TestSlots")));
		for (const TPair<FIntPoint, const TCHAR*>& Press : {TPair<FIntPoint, const TCHAR*>(ChatOnly, TEXT("TestChat")), TPair<FIntPoint, const TCHAR*>(FixedOnly, TEXT("TestFixed")),
			TPair<FIntPoint, const TCHAR*>(Overlap3, TEXT("TestFixed"))})
		{
			Scene.Press(Press.Key);
			Scene.Release(Press.Key);
			Scene.Paint();
			TestEqual(At + FString::Printf(TEXT(": after a press at %d,%d, %s in front"), Press.Key.X, Press.Key.Y, Press.Value), D.Order().Last(), FString(Press.Value));
			TestEqual(At + FString::Printf(TEXT(": after a press at %d,%d, the overlap hits %s"), Press.Key.X, Press.Key.Y, Press.Value), Scene.WindowAt(Overlap3), FString(Press.Value));
			TestEqual(At + TEXT(": arranged as ordered"), OrderText(ArrangedIds()), OrderText(D.Order()));
		}

		// A press that starts a drag raises the window before the drag starts.
		{
			const TSharedPtr<SWidget> Took = Scene.Press(SlotsTitle);
			TestTrue(At + TEXT(": the title bar's press starts a drag of TestSlots"), Took && Took->GetTag() == SPersonalUIFrameWindow::WindowTag && D.GetDragging() == TEXT("TestSlots"));
			TestEqual(At + TEXT(": TestSlots in front while it is dragged"), D.Order().Last(), FString(TEXT("TestSlots")));
			Scene.Release(SlotsTitle);
			TestFalse(At + TEXT(": the drag ends on the release"), D.IsDragging());
			Scene.Paint();
			TestEqual(At + TEXT(": the overlap hits TestSlots"), Scene.WindowAt(Overlap3), FString(TEXT("TestSlots")));
			// Without Quick-show the same press starts no drag, and still raises the window.
			D.Options.bQuickShow = false;
			Scene.Press(FixedOnly);
			Scene.Release(FixedOnly);
			Scene.Press(SlotsTitle);
			TestFalse(At + TEXT(": no Ctrl, the title bar's press starts no drag"), D.IsDragging());
			TestEqual(At + TEXT(": no Ctrl, the press still brings TestSlots to the front"), D.Order().Last(), FString(TEXT("TestSlots")));
			TestTrue(At + TEXT(": no Ctrl, no move cursor on the title bar"), Scene.CursorAt(SlotsTitle) == EMouseCursor::Default);
			Scene.Release(SlotsTitle);
			Scene.Paint();
			// The UI unlocked: the same press starts the drag without a key, and the move cursor shows.
			D.Options.bUiLocked = false;
			TestTrue(At + TEXT(": UI unlocked, no Ctrl: the move cursor on the title bar"), Scene.CursorAt(SlotsTitle) == EMouseCursor::CardinalCross);
			Scene.Press(SlotsTitle);
			TestTrue(At + TEXT(": UI unlocked, no Ctrl: the title bar's press starts a drag of TestSlots"), D.GetDragging() == TEXT("TestSlots") && D.GetDragZone() == EPersonalUIZone::Move);
			TestEqual(At + TEXT(": UI unlocked: TestSlots in front while it is dragged"), D.Order().Last(), FString(TEXT("TestSlots")));
			Scene.Release(SlotsTitle);
			TestFalse(At + TEXT(": UI unlocked: the drag ends on the release"), D.IsDragging());
			Scene.Paint();
		}

		// Pinned windows and Quick-show behave the same in the stack.
		{
			D.Options.bQuickShow = false;
			D.SetPinned(TEXT("TestSlots"), true);
			Scene.Paint();
			// Unlocked and pinned: nothing without Quick-show (the chrome is hidden; there is nothing to grab).
			TestFalse(At + TEXT(": UI unlocked, pinned, no Ctrl: it cannot be moved"), D.CanManipulate(TEXT("TestSlots")));
			TestTrue(At + TEXT(": UI unlocked, pinned, no Ctrl: no move cursor where the title bar was"), Scene.CursorAt(SlotsTitle) == EMouseCursor::Default);
			Scene.Press(SlotsTitle);
			TestFalse(At + TEXT(": UI unlocked, pinned, no Ctrl: a press where the title bar was starts no drag"), D.IsDragging());
			Scene.Release(SlotsTitle);
			D.Options.bQuickShow = true;
			Scene.Paint();
			TestTrue(At + TEXT(": UI unlocked, pinned, Ctrl held: the move cursor on the title bar"), Scene.CursorAt(SlotsTitle) == EMouseCursor::CardinalCross);
			Scene.Press(SlotsTitle);
			TestTrue(At + TEXT(": UI unlocked, pinned, Ctrl held: the title bar's press starts a drag"), D.GetDragging() == TEXT("TestSlots"));
			Scene.Release(SlotsTitle);
			D.Options.bQuickShow = false;
			D.Options.bUiLocked = true;
			Scene.Paint();
			TestEqual(At + TEXT(": pinned in front, the overlap hits TestSlots' content"), Scene.WindowAt(Overlap3), FString(TEXT("TestSlots")));
			Scene.Press(ChatOnly);
			Scene.Release(ChatOnly);
			Scene.Paint();
			TestEqual(At + TEXT(": a press on TestChat brings it over the pinned window"), Scene.WindowAt(Overlap3), FString(TEXT("TestChat")));
			D.Options.bQuickShow = true;
			Scene.Paint();
			TestEqual(At + TEXT(": with Quick-show held, the same order"), Scene.WindowAt(Overlap3), FString(TEXT("TestChat")));
			Scene.Press(SlotsTitle);
			Scene.Release(SlotsTitle);
			Scene.Paint();
			TestEqual(At + TEXT(": with Quick-show held, a press on the pinned window's title bar brings it to the front"), Scene.WindowAt(Overlap3), FString(TEXT("TestSlots")));
			D.Options.bQuickShow = false;
			Scene.Paint();
			TestEqual(At + TEXT(": Quick-show let go, the pinned window stays in front"), Scene.WindowAt(Overlap3), FString(TEXT("TestSlots")));
			D.SetPinned(TEXT("TestSlots"), false);
		}
		PersonalUIWindows::CloseAll();
	}
	return true;
}

// Stage D2: the cursor under a resting pointer. Slate asks for the cursor only on a pointer move, so the desk asks again itself
// when what its rules give the pointer's place changes: Quick-show pressed or let go, the UI lock switched, a pin.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowFrameRestingCursorTest, "ACE.Personal.UI.WindowFrame.RestingCursor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowFrameRestingCursorTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWindowFrameTests;
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		AddError(TEXT("Slate has no renderer: the windows cannot be painted into the hit-test grid."));
		return false;
	}
	FScaleFixture Scale;
	FSaveFixture Save(TEXT("RestingCursor.json"));
	struct FPointerFixture
	{
		~FPointerFixture() { PersonalUIWindows::SetPointerForTests(TOptional<FIntPoint>()); }
	} Pointer;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		const FIntPoint Screen = FreshDesk(Step);
		auto P = [Step](float X, float Y) { return FIntPoint(Css(X, Step), Css(Y, Step)); };
		FHitScene Scene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
		// TestSlots (title bar, Pin, every edge resizes) and TestChat (no title bar, every edge resizes), apart.
		OpenTest(TEXT("TestSlots"));
		OpenTest(TEXT("TestChat"));
		{
			const FHoldQuickShow Hold(D);
			PlaceAt(D, TEXT("TestSlots"), P(100.f, 80.f));
			PlaceAt(D, TEXT("TestChat"), P(500.f, 300.f));
		}
		const FIntRect Slots = D.Rect(TEXT("TestSlots")), Chat = D.Rect(TEXT("TestChat"));
		// The pointer rests on a place and is never moved: only the desk's frames pass (Scene.Paint ticks the desk twice).
		struct FPlace
		{
			const TCHAR* Name;
			FIntPoint At;
			EMouseCursor::Type Cursor;
		};
		const FPlace Places[] = {
			{TEXT("TestSlots' title bar (move)"), Slots.Min + MovePoint(D, TEXT("TestSlots")), EMouseCursor::CardinalCross},
			{TEXT("TestChat's move band (move)"), Chat.Min + MovePoint(D, TEXT("TestChat")), EMouseCursor::CardinalCross},
			{TEXT("TestChat's right edge (resize)"), FIntPoint(Chat.Max.X - 2, Chat.Min.Y + Chat.Height() / 2), EMouseCursor::ResizeLeftRight},
			{TEXT("TestChat's bottom edge (resize)"), FIntPoint(Chat.Min.X + Chat.Width() / 2, Chat.Max.Y - 2), EMouseCursor::ResizeUpDown},
			{TEXT("TestSlots' bottom right corner (resize)"), FIntPoint(Slots.Max.X - 2, Slots.Max.Y - 2), EMouseCursor::ResizeSouthEast},
		};
		// One change with the pointer at rest: the desk asks Slate again on the frame of the change and on the next, then no more;
		// and the cursor Slate then gets from the windows is the wanted one.
		auto Change = [&](const FString& What, const FPlace& Place, TFunction<void()> Do, EMouseCursor::Type Wanted)
		{
			const int32 Before = PersonalUIWindows::NumCursorQueriesAsked();
			Do();
			Scene.Paint();
			TestEqual(What + TEXT(": the desk asks for the cursor again with no pointer move, on two frames"), PersonalUIWindows::NumCursorQueriesAsked() - Before, 2);
			TestTrue(What + TEXT(": the desk's own rule gives the cursor"), PersonalUIWindows::CursorAt(Place.At) == Wanted);
			TestTrue(What + TEXT(": the windows answer the query with the cursor"), Scene.CursorAt(Place.At) == Wanted);
			Scene.Paint();
			TestEqual(What + TEXT(": nothing more is asked while nothing changes"), PersonalUIWindows::NumCursorQueriesAsked() - Before, 2);
		};
		for (const FPlace& Place : Places)
		{
			const FString Here = At + TEXT(", ") + Place.Name;
			D.Options.bQuickShow = false;
			D.Options.bUiLocked = true;
			PersonalUIWindows::SetPointerForTests(Place.At);
			Scene.Paint();
			Scene.Paint();
			const int32 Rest = PersonalUIWindows::NumCursorQueriesAsked();
			TestTrue(Here + TEXT(": locked, no Ctrl: the default cursor"), Scene.CursorAt(Place.At) == EMouseCursor::Default);
			Scene.Paint();
			TestEqual(Here + TEXT(": at rest nothing is asked"), PersonalUIWindows::NumCursorQueriesAsked(), Rest);

			Change(Here + TEXT(", Quick-show down"), Place, [&D] { D.Options.bQuickShow = true; }, Place.Cursor);
			Change(Here + TEXT(", Quick-show up"), Place, [&D] { D.Options.bQuickShow = false; }, EMouseCursor::Default);
			Change(Here + TEXT(", UI unlocked"), Place, [&D] { D.Options.bUiLocked = false; }, Place.Cursor);
			Change(Here + TEXT(", UI locked"), Place, [&D] { D.Options.bUiLocked = true; }, EMouseCursor::Default);
		}

		// A pinned window: its chrome and its move cursor come with Quick-show and go with it, under the resting pointer; the UI
		// lock alone changes nothing there, so nothing is asked.
		{
			const FPlace Title = Places[0];
			const FString Here = At + TEXT(", TestSlots pinned, where its title bar is");
			D.Options.bQuickShow = false;
			D.Options.bUiLocked = false;
			PersonalUIWindows::SetPointerForTests(Title.At);
			Scene.Paint();
			Scene.Paint();
			TestTrue(Here + TEXT(": UI unlocked, not pinned: the move cursor"), Scene.CursorAt(Title.At) == EMouseCursor::CardinalCross);
			Change(Here + TEXT(", pinned"), Title, [&D] { D.SetPinned(TEXT("TestSlots"), true); }, EMouseCursor::Default);
			Change(Here + TEXT(", Quick-show down"), Title, [&D] { D.Options.bQuickShow = true; }, EMouseCursor::CardinalCross);
			TestTrue(Here + TEXT(", Quick-show down: the chrome shows"), D.IsChromeShown(TEXT("TestSlots")));
			Change(Here + TEXT(", Quick-show up"), Title, [&D] { D.Options.bQuickShow = false; }, EMouseCursor::Default);
			TestFalse(Here + TEXT(", Quick-show up: the chrome is hidden"), D.IsChromeShown(TEXT("TestSlots")));
			const int32 Before = PersonalUIWindows::NumCursorQueriesAsked();
			D.Options.bUiLocked = true;
			Scene.Paint();
			TestEqual(Here + TEXT(", UI locked: the cursor is the same, nothing is asked"), PersonalUIWindows::NumCursorQueriesAsked(), Before);
			Change(Here + TEXT(", unpinned with the UI unlocked"), Title, [&D] { D.Options.bUiLocked = false; D.SetPinned(TEXT("TestSlots"), false); }, EMouseCursor::CardinalCross);
		}

		// A window in front covers the one behind: no move cursor from a title bar that is covered.
		{
			D.Options.bQuickShow = true;
			PlaceAt(D, TEXT("TestChat"), FIntPoint(Slots.Min.X + Css(40.f, Step), Slots.Min.Y - Css(60.f, Step)));
			PersonalUIWindows::Raise(TEXT("TestChat"));
			const FIntPoint Covered = Slots.Min + MovePoint(D, TEXT("TestSlots"));
			TestTrue(At + TEXT(": TestChat's body lies over TestSlots' title bar"), D.BodyRect(TEXT("TestChat")).Contains(Covered) && D.ZoneAt(TEXT("TestChat"), Covered - D.Rect(TEXT("TestChat")).Min) == EPersonalUIZone::Body);
			TestTrue(At + TEXT(": covered title bar: the desk's rule gives the default cursor"), PersonalUIWindows::CursorAt(Covered) == EMouseCursor::Default);
			Scene.Paint();
			TestTrue(At + TEXT(": covered title bar: the windows give no move cursor"), Scene.CursorAt(Covered) != EMouseCursor::CardinalCross);
		}
		PersonalUIWindows::SetPointerForTests(TOptional<FIntPoint>());
		PersonalUIWindows::CloseAll();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowFrameLayerOrderTest, "ACE.Personal.UI.WindowFrame.LayerOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowFrameLayerOrderTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWindowFrameTests;
	using namespace PersonalUILayerOrder;
	// The game viewport's overlay, with stand-ins: the plugin windows (1500), the new windows (1499), the modal layer (5000).
	const TSharedRef<SOverlay> Viewport = SNew(SOverlay);
	const TSharedRef<SBox> Plugins = SNew(SBox), Windows = SNew(SBox), Modal = SNew(SBox), Manager = SNew(SBox);
	Viewport->AddSlot(1500)[Plugins];
	Viewport->AddSlot(BackZOrder)[Windows];
	Viewport->AddSlot(ModalZOrder)[Modal];
	SetWindowLayer(Windows);
	ON_SCOPE_EXIT { SetWindowLayer(nullptr); };
	auto Index = [](const TSharedRef<SWidget>& W) { return GetPaintIndex(W); };

	TestTrue(TEXT("at the start the plugin windows are in front of the new windows"), Index(Windows) < Index(Plugins));
	const TPair<FName, FName> OnNewWindow[] = {{NAME_None, FName(TEXT("SConstraintCanvas"))}, {SPersonalUIFrameWindow::WindowTag, FName(TEXT("SPersonalUIFrameWindow"))}, {NAME_None, FName(TEXT("STextBlock"))}};
	const TPair<FName, FName> OnPluginWindow[] = {{NAME_None, FName(TEXT("SACEPluginDesktop"))}, {NAME_None, FName(TEXT("SConstraintCanvas"))}};
	const TPair<FName, FName> OnWorld[] = {{NAME_None, FName(TEXT("SViewport"))}};
	TestEqual(TEXT("a press on a new window"), ClassifyNames(OnNewWindow), EFront::NewWindows);
	TestEqual(TEXT("a press on a plugin window"), ClassifyNames(OnPluginWindow), EFront::PluginWindows);
	TestEqual(TEXT("a press on the world"), ClassifyNames(OnWorld), EFront::None);
	{
		// A real frame window carries the tag.
		PersonalUIWindows::Desk().Open(Spec(TEXT("TestFixed")));
		const TSharedRef<SPersonalUIFrameWindow> Frame = SNew(SPersonalUIFrameWindow).Id(TEXT("TestFixed"))[SNew(SBox)];
		const SWidget* Path[] = {&Windows.Get(), &Frame.Get()};
		TestEqual(TEXT("a press on a frame window"), ClassifyWidgets(Path), EFront::NewWindows);
		PersonalUIWindows::Desk().Close(TEXT("TestFixed"));
	}

	BringNewWindowsToFront();
	TestTrue(TEXT("a test window over a plugin window"), Index(Windows) > Index(Plugins));
	TestTrue(TEXT("new windows in front"), AreNewWindowsInFront());
	Viewport->AddSlot(1600)[Manager];
	TestTrue(TEXT("the Plugin Manager opened later is in front"), Index(Manager) > Index(Windows) && !AreNewWindowsInFront());
	BringNewWindowsToFront();
	TestTrue(TEXT("a test window over the Plugin Manager"), Index(Windows) > Index(Manager) && Index(Windows) > Index(Plugins));
	TestEqual(TEXT("in front at order 1600"), GetZOrder(Windows), FrontZOrder);
	TestTrue(TEXT("the ConfirmWindow stays over the new windows"), Index(Modal) == Viewport->GetChildren()->Num() - 1);
	SendNewWindowsBack();
	TestTrue(TEXT("a plugin window over a test window"), Index(Windows) < Index(Plugins) && Index(Windows) < Index(Manager));
	TestTrue(TEXT("a ConfirmWindow stays over a plugin window brought to the front"), Index(Modal) == Viewport->GetChildren()->Num() - 1);
	BringNewWindowsToFront();
	BringNewWindowsToFront();
	TestTrue(TEXT("twice in front is still in front, under the ConfirmWindow"), AreNewWindowsInFront() && Index(Modal) == Viewport->GetChildren()->Num() - 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowFrameEscapeTest, "ACE.Personal.UI.WindowFrame.Escape",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowFrameEscapeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWindowFrameTests;
	FSaveFixture Save(TEXT("Escape.json"));
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
	PersonalUIWindows::Desk().SetScreen(FIntPoint(1920, 1080), 100);
	PersonalUIFrameTest::OpenOnDesk();
	TestEqual(TEXT("four test windows open"), PersonalUIWindows::Desk().Order().Num(), 4);
	PersonalUIWindows::SetPinned(TEXT("TestSlots"), true);
	PersonalUIWindows::Raise(TEXT("TestChat"));
	// Order back to front: TestFixed, TestSlots (pinned), TestFull, TestChat. Opened in the order TestFixed, TestSlots, TestChat, TestFull.
	// 2026-11-30 (gvbz, audit): Escape closes the window opened last, then the one before it, whichever is in front.
	TestTrue(TEXT("Escape closes a window"), FPersonalNewInterface::HandleEscape(false));
	TestFalse(TEXT("the window opened last first: TestFull (TestChat is in front and stays)"), PersonalUIWindows::IsOpen(TEXT("TestFull")) || !PersonalUIWindows::IsOpen(TEXT("TestChat")));
	TestTrue(TEXT("Escape again"), FPersonalNewInterface::HandleEscape(false));
	TestFalse(TEXT("then the one opened before it: TestChat"), PersonalUIWindows::IsOpen(TEXT("TestChat")));
	TestTrue(TEXT("Escape again"), FPersonalNewInterface::HandleEscape(false));
	TestFalse(TEXT("a pinned window is passed over: TestFixed"), PersonalUIWindows::IsOpen(TEXT("TestFixed")));
	TestFalse(TEXT("only the pinned window is left: Escape goes on to retail"), FPersonalNewInterface::HandleEscape(false));
	TestTrue(TEXT("TestSlots stays open"), PersonalUIWindows::IsOpen(TEXT("TestSlots")));
	PersonalUIWindows::Close(TEXT("TestSlots"));
	PersonalUIFrameTest::OpenOnDesk();
	TestTrue(TEXT("closed windows keep their saved state (TestSlots still pinned)"), PersonalUIWindows::Desk().IsPinned(TEXT("TestSlots")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowFrameConfirmSourceTest, "ACE.Personal.UI.WindowFrame.ConfirmSource",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowFrameConfirmSourceTest::RunTest(const FString& Parameters)
{
	TArray<FString> Answers;
	TSharedPtr<SPersonalUIConfirm> Confirm;
	Confirm = SNew(SPersonalUIConfirm)
		.Form(*FPersonalUIConfirmForm::Find(TEXT("ConfirmLogOff")))
		.OnAnswer(FOnPersonalUIConfirmAnswer::CreateLambda([&Answers, &Confirm](const FString& Button)
		{
			Answers.Add(Button + TEXT(" (") + Confirm->GetAnswerSource() + TEXT(")"));
		}));
	// Stage E5: Ok is at the left now.
	Confirm->GetButtons()[0]->Click();
	Confirm->GetWindow()->GetCloseButton()->Click();
	Confirm->OnKeyDown(FGeometry(), FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0));
	Confirm->AnswerCancel();
	TestEqual(TEXT("four answers"), Answers.Num(), 4);
	if (Answers.Num() == 4)
	{
		TestEqual(TEXT("a button"), Answers[0], FString(TEXT("Ok (button)")));
		TestEqual(TEXT("the close button"), Answers[1], FString(TEXT("Cancel (close)")));
		TestEqual(TEXT("Escape on the window"), Answers[2], FString(TEXT("Cancel (escape)")));
		TestEqual(TEXT("Escape from the Escape order"), Answers[3], FString(TEXT("Cancel (escape)")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowFramePicturesTest, "ACE.Personal.UI.WindowFrame.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowFramePicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWindowFrameTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FScaleFixture Scale;
	FSaveFixture Save(TEXT("Pictures.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FString Out = PictureDir() / TEXT("Frames");
	TArray<FString> Summary;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	D.Options = FPersonalUIDeskOptions();

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		PersonalUIWindows::CloseAll();
		for (const FPersonalUIWindowSpec& Each : PersonalUIFrameTest::Specs())
		{
			PersonalUIWindows::Forget(Each.Id);
		}
		D.Options = FPersonalUIDeskOptions();
		// The same screen in css px at every step: 1100 by 640.
		const FIntPoint Screen(Css(1100.f, Step), Css(640.f, Step));
		D.SetScreen(Screen, Step);
		PersonalUIFrameTest::OpenOnDesk();
		// Fixed places (css px), apart from each other.
		PlaceAt(D, TEXT("TestFixed"), FIntPoint(Css(24.f, Step), Css(24.f, Step)));
		PlaceAt(D, TEXT("TestSlots"), FIntPoint(Css(400.f, Step), Css(24.f, Step)));
		PlaceAt(D, TEXT("TestChat"), FIntPoint(Css(24.f, Step), Css(330.f, Step)));
		PlaceAt(D, TEXT("TestFull"), FIntPoint(Css(700.f, Step), Css(24.f, Step)));
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		const TSharedPtr<SPersonalUIFrameWindow> Slots = PersonalUIWindows::Find(TEXT("TestSlots"));
		auto BodyNow = [&Slots] { return Slots && Slots->GetWindow() ? RectOf(Slots->GetWindow()->GetBody()) : FIntRect(); };
		const FString Base = Out / FString::Printf(TEXT("%d/Frames"), Step);

		const FPicture Opened = Render(Root, Screen);
		const FIntRect BodyOpened = BodyNow();
		TestTrue(FString::Printf(TEXT("%d%%: as opened saved"), Step), SavePng(Base + TEXT("_opened.png"), Opened));
		TestEqual(FString::Printf(TEXT("%d%%: TestSlots' body where the desk puts it"), Step), BodyOpened, D.BodyRect(TEXT("TestSlots")));

		D.SetPinned(TEXT("TestSlots"), true);
		const FPicture Pinned = Render(Root, Screen);
		const FIntRect BodyPinned = BodyNow();
		SavePng(Base + TEXT("_pinned.png"), Pinned);
		D.Options.bQuickShow = true;
		const FPicture Shown = Render(Root, Screen);
		const FIntRect BodyShown = BodyNow();
		SavePng(Base + TEXT("_pinned_quickshow.png"), Shown);
		TestEqual(FString::Printf(TEXT("%d%%: pinned, the body has not moved"), Step), BodyPinned, BodyOpened);
		TestEqual(FString::Printf(TEXT("%d%%: pinned with Quick-show, the body has not moved"), Step), BodyShown, BodyOpened);
		// Pinned with Quick-show is drawn as opened, the Pin button's green mark aside.
		const FIntRect Window = D.Rect(TEXT("TestSlots"));
		const FDiff SameAsOpened = Compare(Shown, Opened, BodyOpened, BodyOpened, 0);
		TestTrue(FString::Printf(TEXT("%d%%: pinned with Quick-show, the body drawn as opened (mean %.2f)"), Step, SameAsOpened.Mean), SameAsOpened.Mean < 0.01);
		// Pinned: nothing of the chrome is drawn; the title bar's place shows the ground.
		const FIntPoint TitleMid(Window.Min.X + Window.Width() / 3, Window.Min.Y + D.FramePx(TEXT("TestSlots")) + D.TitlePx(TEXT("TestSlots")) / 2);
		const FColor GroundAt = Pinned.At(TitleMid.X, TitleMid.Y);
		TestTrue(FString::Printf(TEXT("%d%%: pinned, no title bar (%d,%d,%d)"), Step, GroundAt.R, GroundAt.G, GroundAt.B),
			FMath::Abs(GroundAt.R - 0x30) <= 2 && FMath::Abs(GroundAt.G - 0x30) <= 2 && FMath::Abs(GroundAt.B - 0x34) <= 2);
		D.Options.bQuickShow = false;
		D.SetPinned(TEXT("TestSlots"), false);
		// Quick-show held from here on, for the drags below; no window is pinned, so nothing is drawn differently.
		D.Options.bQuickShow = true;

		// The thin frame's line (stage D1, prompt 1c: every thin line is thin-line, #907854): TestChat's and TestSlots' outermost
		// frame pixel, at the middle of the left edge. Their frame is the frame_thin bake, which has that color already.
		for (const TCHAR* Id : {TEXT("TestChat"), TEXT("TestSlots")})
		{
			const FIntRect R = D.Rect(Id);
			const FColor Line = Opened.At(R.Min.X, R.Min.Y + R.Height() / 2);
			Summary.Add(FString::Printf(TEXT("%d %s's frame line at its left edge: %d,%d,%d (thin-line 144,120,84)"), Step, Id, Line.R, Line.G, Line.B));
			AddInfo(Summary.Last());
			TestTrue(FString::Printf(TEXT("%d%%: %s's frame line is thin-line #907854 (%d,%d,%d)"), Step, Id, Line.R, Line.G, Line.B),
				FMath::Abs(Line.R - 0x90) <= 2 && FMath::Abs(Line.G - 0x78) <= 2 && FMath::Abs(Line.B - 0x54) <= 2);
		}

		// A snap guide while TestChat is dragged under TestFixed.
		const FIntRect Fixed = D.Rect(TEXT("TestFixed"));
		const FIntRect Chat = D.Rect(TEXT("TestChat"));
		D.BeginDrag(TEXT("TestChat"), EPersonalUIZone::Move);
		D.DragTo(FIntPoint(Fixed.Min.X + 3 - Chat.Min.X, Fixed.Max.Y + 4 - Chat.Min.Y), false);
		const TArray<FIntRect> Guides = D.Guides();
		const FPicture Snap = Render(Root, Screen);
		SavePng(Base + TEXT("_snap.png"), Snap);
		TestTrue(FString::Printf(TEXT("%d%%: snapped under TestFixed"), Step), D.Rect(TEXT("TestChat")).Min == FIntPoint(Fixed.Min.X, Fixed.Max.Y));
		TestTrue(FString::Printf(TEXT("%d%%: guides while dragging (%d)"), Step, Guides.Num()), Guides.Num() >= 2);
		for (const FIntRect& G : Guides)
		{
			const FIntPoint Mid = G.Min + G.Size() / 2;
			const FColor C = Snap.At(FMath::Clamp(Mid.X, 0, Snap.W - 1), FMath::Clamp(Mid.Y, 0, Snap.H - 1));
			TestTrue(FString::Printf(TEXT("%d%%: the guide %s is drawn in focus (%d,%d,%d)"), Step, *RectText(G), C.R, C.G, C.B),
				FMath::Abs(C.R - 0x6d) <= 3 && FMath::Abs(C.G - 0xd1) <= 3 && FMath::Abs(C.B - 0xff) <= 3);
		}
		D.EndDrag();
		const FPicture After = Render(Root, Screen);
		TestEqual(FString::Printf(TEXT("%d%%: no guide after the drag"), Step), D.Guides().Num(), 0);
		SavePng(Base + TEXT("_snapped.png"), After);

		// The frame and window buttons against the B1 pieces: the top corners of TestFixed (thin, title, Close) against
		// ConfirmLogOff, and of TestFull (full, title, Close at the right) against ConfirmDeletePage, as the client draws them and
		// as the palette's references draw them.
		for (const TPair<const TCHAR*, const TCHAR*>& Pair : {TPair<const TCHAR*, const TCHAR*>(TEXT("TestFixed"), TEXT("ConfirmLogOff")),
			TPair<const TCHAR*, const TCHAR*>(TEXT("TestFull"), TEXT("ConfirmDeletePage"))})
		{
			const FIntRect Ours = D.Rect(Pair.Key);
			const int32 F = D.FramePx(Pair.Key), T = D.TitlePx(Pair.Key);
			const int32 Margin = Css(10.f, Step);
			// Right: frame, title bar end and Close (40 css px; Pin is left of it); left: 80 css px of frame and title bar.
			const int32 RightW = Css(40.f, Step), LeftW = Css(80.f, Step), Tall = F + T + Css(4.f, Step) + Margin;
			const FIntRect OursLeft(Ours.Min.X - Margin, Ours.Min.Y - Margin, Ours.Min.X + LeftW, Ours.Min.Y - Margin + Tall);
			const FIntRect OursRight(Ours.Max.X - RightW, Ours.Min.Y - Margin, Ours.Max.X + Margin, Ours.Min.Y - Margin + Tall);

			// The client's ConfirmWindow, drawn the same way.
			const TSharedRef<SPersonalUIConfirm> Confirm = SNew(SPersonalUIConfirm).Form(*FPersonalUIConfirmForm::Find(Pair.Value));
			const TSharedRef<SWidget> ConfirmRoot = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot()[SNew(SPersonalUIScaler)[SNew(SPersonalUISnapCenter)[Confirm]]];
			const FIntPoint ConfirmSize(Css(600.f, Step), Css(400.f, Step));
			const FPicture Client = Render(ConfirmRoot, ConfirmSize);
			const FIntRect CW = RectOf(Confirm->GetWindow());
			const FIntRect ClientLeft(CW.Min.X - Margin, CW.Min.Y - Margin, CW.Min.X + LeftW, CW.Min.Y - Margin + Tall);
			const FIntRect ClientRight(CW.Max.X - RightW, CW.Min.Y - Margin, CW.Max.X + Margin, CW.Min.Y - Margin + Tall);
			const FDiff LeftClient = Compare(After, Client, OursLeft, ClientLeft, 0);
			const FDiff RightClient = Compare(After, Client, OursRight, ClientRight, 0);
			SavePng(Base + FString::Printf(TEXT("_%s_corners.png"), Pair.Key), Crop(After, FIntRect(OursLeft.Min, FIntPoint(OursRight.Max.X, OursRight.Max.Y))));
			Summary.Add(FString::Printf(TEXT("%d %s against the client's %s: top left mean %.2f, share > 24 %.2f%%; top right mean %.2f, share %.2f%%"),
				Step, Pair.Key, Pair.Value, LeftClient.Mean, LeftClient.Share * 100.0, RightClient.Mean, RightClient.Share * 100.0));
			AddInfo(Summary.Last());
			TestTrue(FString::Printf(TEXT("%d%%: %s's corners drawn as the client's %s"), Step, Pair.Key, Pair.Value),
				LeftClient.Share <= 0.002 && RightClient.Share <= 0.002);

			FPicture Reference;
			FString RectsJson;
			TSharedPtr<FJsonObject> Rects;
			if (ThemeDir().IsEmpty() || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Pair.Value), Reference)
				|| !FFileHelper::LoadFileToString(RectsJson, *(ThemeDir() / TEXT("Reference/rects.json")))
				|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(RectsJson), Rects) || !Rects)
			{
				AddInfo(TEXT("The palette's reference pictures are not on this computer: compared with the client only."));
				continue;
			}
			const TSharedPtr<FJsonObject>* StepObject = nullptr;
			const TSharedPtr<FJsonObject>* WindowObject = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* WindowRect = nullptr;
			FIntPoint RMin, RMax;
			if (PersonalUIWholePicture::Compared(Step))
			{
				// The reference is the client's own picture, its window 48 css px in.
				RMin = FIntPoint(Css(48.f, Step), Css(48.f, Step));
				RMax = FIntPoint(Reference.W - Css(48.f, Step), RMin.Y);
			}
			else if (!Rects->TryGetObjectField(FString::FromInt(Step), StepObject) || !(*StepObject)->TryGetObjectField(Pair.Value, WindowObject)
				|| !(*WindowObject)->TryGetArrayField(TEXT("window"), WindowRect) || WindowRect->Num() != 4)
			{
				AddError(FString::Printf(TEXT("rects.json has no %s at %d%%"), Pair.Value, Step));
				continue;
			}
			else
			{
				RMin = FIntPoint(FMath::RoundToInt((*WindowRect)[0]->AsNumber()), FMath::RoundToInt((*WindowRect)[1]->AsNumber()));
				RMax = FIntPoint(FMath::RoundToInt((*WindowRect)[0]->AsNumber() + (*WindowRect)[2]->AsNumber()), RMin.Y);
			}
			const FIntRect RefLeft(RMin.X - Margin, RMin.Y - Margin, RMin.X + LeftW, RMin.Y - Margin + Tall);
			const FIntRect RefRight(RMax.X - RightW, RMin.Y - Margin, RMax.X + Margin, RMin.Y - Margin + Tall);
			const FDiff LeftRef = Compare(After, Reference, OursLeft, RefLeft, 1);
			const FDiff RightRef = Compare(After, Reference, OursRight, RefRight, 1);
			Summary.Add(FString::Printf(TEXT("%d %s against the reference %s: top left mean %.2f, share > 24 %.2f%% (offset %d,%d); top right mean %.2f, share %.2f%% (offset %d,%d)"),
				Step, Pair.Key, Pair.Value, LeftRef.Mean, LeftRef.Share * 100.0, LeftRef.Offset.X, LeftRef.Offset.Y,
				RightRef.Mean, RightRef.Share * 100.0, RightRef.Offset.X, RightRef.Offset.Y));
			AddInfo(Summary.Last());
			TestTrue(FString::Printf(TEXT("%d%%: %s's corners match the reference %s (mean %.2f and %.2f)"), Step, Pair.Key, Pair.Value, LeftRef.Mean, RightRef.Mean),
				LeftRef.Mean <= 1.0 && RightRef.Mean <= 1.0 && LeftRef.Share <= 0.005 && RightRef.Share <= 0.005);
		}

		// The ground's color (stage D1, prompt 1b): TestFull's body (its caption's row and 8 css px at the sides and bottom left out)
		// against the reference ConfirmDeletePage's body (the text and buttons left out with 4 css px around them). The two bodies
		// differ in height, so their fades differ: the color is compared at the reference's brightness, within 1 level per channel;
		// the raw means are reported. At 90 and 110 (no palette rectangles) the body's places are the 100% ones at the step's scale.
		{
			const FIntRect Body = D.BodyRect(TEXT("TestFull"));
			const int32 In = Css(8.f, Step);
			const FIntRect Area(Body.Min.X + In, Body.Min.Y + Css(30.f, Step), Body.Max.X - In, Body.Max.Y - In);
			const PersonalUIGroundCheck::FMean Ours = PersonalUIGroundCheck::Mean(After, Area);

			FPicture Reference;
			FString RectsJson;
			TSharedPtr<FJsonObject> Rects;
			const TSharedPtr<FJsonObject>* StepObject = nullptr;
			const TSharedPtr<FJsonObject>* WindowObject = nullptr;
			const double RectScale = double(Step) / PersonalUIWholePicture::RectsStep(Step);
			auto RectAt = [&WindowObject, RectScale](const TCHAR* Key, int32 Index, double Out[4])
			{
				const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
				if (!(*WindowObject)->TryGetArrayField(Key, Values) || Values->Num() == 0)
				{
					return false;
				}
				// One rectangle is four numbers; several are a list of them.
				const TArray<TSharedPtr<FJsonValue>> R = (*Values)[0]->Type == EJson::Number ? *Values : (Values->IsValidIndex(Index) ? (*Values)[Index]->AsArray() : TArray<TSharedPtr<FJsonValue>>());
				if (R.Num() != 4)
				{
					return false;
				}
				for (int32 K = 0; K < 4; ++K)
				{
					Out[K] = R[K]->AsNumber() * RectScale;
				}
				return true;
			};
			double Win[4], Title[4], Text[4], Button1[4], Button2[4];
			if (ThemeDir().IsEmpty() || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/ConfirmDeletePage.png"), Step), Reference)
				|| !FFileHelper::LoadFileToString(RectsJson, *(ThemeDir() / TEXT("Reference/rects.json")))
				|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(RectsJson), Rects) || !Rects
				|| !Rects->TryGetObjectField(PersonalUIWholePicture::RectsKey(Step), StepObject) || !(*StepObject)->TryGetObjectField(TEXT("ConfirmDeletePage"), WindowObject)
				|| !RectAt(TEXT("window"), 0, Win) || !RectAt(TEXT("titlebar"), 0, Title) || !RectAt(TEXT("text"), 0, Text)
				|| !RectAt(TEXT("buttons"), 0, Button1) || !RectAt(TEXT("buttons"), 1, Button2))
			{
				AddInfo(TEXT("The palette's reference pictures are not on this computer: the ground's color is not compared."));
			}
			else
			{
				const double S = Step / 100.0, Frame = 6.0 * S, Around = 4.0 * S;
				auto Whole = [](double X0, double Y0, double X1, double Y1)
				{
					return FIntRect(FMath::RoundToInt(X0), FMath::RoundToInt(Y0), FMath::RoundToInt(X1), FMath::RoundToInt(Y1));
				};
				const FIntRect RefBody = Whole(Title[0], Title[1] + Title[3], Win[0] + Win[2] - Frame, Win[1] + Win[3] - Frame);
				TArray<FIntRect> Skip;
				for (const double* R : {Text, Button1, Button2})
				{
					Skip.Add(Whole(R[0] - Around, R[1] - Around, R[0] + R[2] + Around, R[1] + R[3] + Around));
				}
				const PersonalUIGroundCheck::FMean Theirs = PersonalUIGroundCheck::Mean(Reference, RefBody, Skip);
				const PersonalUIGroundCheck::FMean Scaled = Ours.ScaledTo(Theirs);
				const double Largest = Scaled.LargestDiff(Theirs);
				Summary.Add(FString::Printf(TEXT("%d TestFull's ground (%s) against the reference ConfirmDeletePage's body (%s): client %s, reference %s; client at the reference's brightness %s, largest difference %.2f"),
					Step, *RectText(Area), *RectText(RefBody), *Ours.ToString(), *Theirs.ToString(), *Scaled.ToString(), Largest));
				AddInfo(Summary.Last());
				TestTrue(FString::Printf(TEXT("%d%%: TestFull's ground color, at the reference's brightness, within 1 level of the reference ConfirmDeletePage (client %s, reference %s)"),
					Step, *Scaled.ToString(), *Theirs.ToString()), Largest <= 1.0);
			}
		}


		// Overlapping windows: TestFull dragged over TestFixed and TestSlots, then a press on TestFixed brings it to the front.
		// The front window's area must be the window drawn alone at the same place: nothing of a window behind shows through.
		{
			auto MaxDiff = [](const FPicture& A, const FPicture& B, const FIntRect& R)
			{
				TPair<int32, FIntPoint> Max(0, FIntPoint::ZeroValue);
				for (int32 Y = FMath::Max(0, R.Min.Y); Y < FMath::Min(R.Max.Y, A.H); ++Y)
				{
					for (int32 X = FMath::Max(0, R.Min.X); X < FMath::Min(R.Max.X, A.W); ++X)
					{
						const FColor C = A.At(X, Y), E = B.At(X, Y);
						const int32 Diff = FMath::Max3(FMath::Abs(C.R - E.R), FMath::Abs(C.G - E.G), FMath::Abs(C.B - E.B));
						if (Diff > Max.Key)
						{
							Max = TPair<int32, FIntPoint>(Diff, FIntPoint(X, Y) - R.Min);
						}
					}
				}
				return Max;
			};
			// The picture of one window alone at its place: the others closed for it, then opened again (saved places).
			FIntRect AloneRect;
			auto Alone = [&](const TCHAR* Id)
			{
				for (const FPersonalUIWindowSpec& Each : PersonalUIFrameTest::Specs())
				{
					if (Each.Id != Id)
					{
						PersonalUIWindows::Close(Each.Id);
					}
				}
				const FPicture Picture = Render(Root, Screen);
				AloneRect = D.Rect(Id);
				PersonalUIFrameTest::OpenOnDesk();
				return Picture;
			};
			auto CheckFront = [&](const FPicture& Picture, const TCHAR* Id, const TCHAR* Name)
			{
				const FIntRect R = D.Rect(Id);
				const FPicture Single = Alone(Id);
				TestEqual(FString::Printf(TEXT("%d%%: %s, %s alone at the same place"), Step, Name, Id), AloneRect, R);
				// Inside the frame line (ground, title bar, buttons, content): strict. The frame line itself is reported: where the
				// frame's bake is partly see-through, nothing of the window is under it, so what lies behind the window shows a little.
				const int32 F = D.FramePx(Id);
				const FIntRect Inner(R.Min + FIntPoint(F, F), R.Max - FIntPoint(F, F));
				const FDiff Diff = Compare(Picture, Single, Inner, Inner, 0);
				const TPair<int32, FIntPoint> Max = MaxDiff(Picture, Single, Inner);
				const FDiff Whole = Compare(Picture, Single, R, R, 0);
				const TPair<int32, FIntPoint> WholeMax = MaxDiff(Picture, Single, R);
				Summary.Add(FString::Printf(TEXT("%d %s: %s %s against %s alone: inside the frame line mean %.3f, largest %d; with the frame line mean %.3f, largest %d (at %d,%d in the window)"),
					Step, Name, Id, *RectText(R), Id, Diff.Mean, Max.Key, Whole.Mean, WholeMax.Key, WholeMax.Value.X, WholeMax.Value.Y));
				AddInfo(Summary.Last());
				TestTrue(FString::Printf(TEXT("%d%%: %s, %s drawn whole in front (inside the frame line: mean %.3f, largest %d)"), Step, Name, Id, Diff.Mean, Max.Key), Diff.Mean < 0.5 && Max.Key <= 24);
				TestTrue(FString::Printf(TEXT("%d%%: %s, %s with its frame line (mean %.3f)"), Step, Name, Id, Whole.Mean), Whole.Mean < 0.5);
			};

			const FIntRect Full0 = D.Rect(TEXT("TestFull"));
			// The press that starts the drag raises the window first.
			PersonalUIWindows::Raise(TEXT("TestFull"));
			D.BeginDrag(TEXT("TestFull"), EPersonalUIZone::Move);
			D.DragTo(FIntPoint(Css(200.f, Step), Css(60.f, Step)) - Full0.Min, false);
			const FIntRect FullAt = D.Rect(TEXT("TestFull"));
			TestTrue(FString::Printf(TEXT("%d%%: TestFull dragged over TestFixed and TestSlots"), Step),
				FullAt.Max.X > D.Rect(TEXT("TestFixed")).Max.X - Css(80.f, Step) && FullAt.Max.X > D.Rect(TEXT("TestSlots")).Min.X + Css(80.f, Step));
			const FPicture Overlap = Render(Root, Screen);
			SavePng(Base + TEXT("_overlap.png"), Overlap);
			D.EndDrag();
			CheckFront(Overlap, TEXT("TestFull"), TEXT("overlap"));

			// A press on TestFixed where TestFull does not cover it (its left part), as Slate's preview of the press.
			PersonalUIWindows::Raise(TEXT("TestFull"));
			const TSharedPtr<SPersonalUIFrameWindow> FixedWindow = PersonalUIWindows::Find(TEXT("TestFixed"));
			if (FixedWindow)
			{
				FixedWindow->OnPreviewMouseButtonDown(FGeometry(), FPointerEvent());
			}
			TestEqual(FString::Printf(TEXT("%d%%: a press on TestFixed brings it to the front"), Step), D.Order().Last(), FString(TEXT("TestFixed")));
			const FPicture Raised = Render(Root, Screen);
			SavePng(Base + TEXT("_overlap_raised.png"), Raised);
			CheckFront(Raised, TEXT("TestFixed"), TEXT("overlap_raised"));
		}

		// The body fade on short bodies: TestChat at 240 by 120 css px, TestFull at 120, 200 and 480 css px high, and 500 css px
		// (where the palette's fade is unchanged) for comparison. The largest change between two rows next to each other in the
		// body (the mean across the body's middle) must stay small: a hard edge is a jump of most of the fade at once.
		{
			struct FFadeWindow
			{
				const TCHAR* Name;
				bool bFull;
				int32 WidthCss;
				int32 HeightCss;
			};
			const FFadeWindow Fades[] = {{TEXT("TestChat 240x120"), false, 240, 120}, {TEXT("TestFull 120"), true, 360, 120}, {TEXT("TestFull 200"), true, 360, 200},
				{TEXT("TestFull 480"), true, 360, 480}, {TEXT("500 (unchanged)"), true, 360, 500}};
			const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			TArray<TSharedPtr<SPersonalUIWindow>> Windows;
			for (const FFadeWindow& Each : Fades)
			{
				TSharedPtr<SPersonalUIWindow> FadeWindow;
				Row->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(PersonalUIScale::Units(Css(24.f, Step)), PersonalUIScale::Units(Css(24.f, Step)), 0.f, 0.f)
				[
					SAssignNew(FadeWindow, SPersonalUIWindow)
					.bFullFrame(Each.bFull)
					.Title(Each.bFull ? FText::FromString(TEXT("Full")) : FText::GetEmpty())
					.bClose(Each.bFull)
					.bPin(Each.bFull)
					.InsideWidthPx(Css(float(Each.WidthCss), Step))
					[
						SNew(SBox).HeightOverride(PersonalUIScale::Units(Css(float(Each.HeightCss), Step)))
					]
				];
				Windows.Add(FadeWindow);
			}
			const FIntPoint FadeSize(Css(1900.f, Step), Css(640.f, Step));
			const TSharedRef<SWidget> FadeRoot = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot()[SNew(SPersonalUIScaler)[Row]];
			const FPicture Fade = Render(FadeRoot, FadeSize);
			SavePng(Base + TEXT("_fade.png"), Fade);
			TArray<double> Largest;
			for (int32 I = 0; I < Windows.Num(); ++I)
			{
				const FIntRect Body = RectOf(Windows[I]->GetBody());
				// The body's middle across, away from the frame.
				const int32 X0 = Body.Min.X + Body.Width() / 4, X1 = Body.Max.X - Body.Width() / 4;
				double Prev = -1.0, Max = 0.0;
				int32 MaxAt = 0;
				// Two rows in from the body's top and bottom: there the frame's inner edge and the title bar's foot line begin.
				for (int32 Y = Body.Min.Y + 2; Y < Body.Max.Y - 2; ++Y)
				{
					double Sum = 0.0;
					for (int32 X = X0; X < X1; ++X)
					{
						const FColor C = Fade.At(X, Y);
						Sum += (C.R + C.G + C.B) / 3.0;
					}
					const double Mean = Sum / FMath::Max(1, X1 - X0);
					if (Prev >= 0.0 && FMath::Abs(Mean - Prev) > Max)
					{
						Max = FMath::Abs(Mean - Prev);
						MaxAt = Y - Body.Min.Y;
					}
					Prev = Mean;
				}
				Largest.Add(Max);
				Summary.Add(FString::Printf(TEXT("%d fade %s: body %dx%d px, largest change between rows %.2f (at row %d)"), Step, Fades[I].Name, Body.Width(), Body.Height(), Max, MaxAt));
				AddInfo(Summary.Last());
			}
			for (int32 I = 0; I + 1 < Windows.Num(); ++I)
			{
				TestTrue(FString::Printf(TEXT("%d%%: %s, no hard edge in the fade (largest row change %.2f, at 500 css px %.2f)"), Step, Fades[I].Name, Largest[I], Largest.Last()),
					Largest[I] < 8.0);
			}
		}
		PersonalUIWindows::CloseAll();
	}
	FFileHelper::SaveStringToFile(FString::Join(Summary, TEXT("\n")), *(Out / TEXT("Summary.txt")));
	return true;
}
#endif
