#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Layout/WidgetPath.h"
#include "Dat/ACEDatTextLayout.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Input/Events.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEInputBindings.h"
#include "ACEKeyboardRouter.h"
#include "ACEOlthoi.h"
#include "ACEOpcodes.h"
#include "ACERuntimeOptions.h"
#include "ACESession.h"
#include "Protocol/ACEBinaryReader.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACERetailTextBlock.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUILayoutResolver.h"
#include "UI/ACEUIResourceResolver.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalNewInterfaceSubsystem.h"
#include "Personal/UI/PersonalNewInterfaceSwitch.h"
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIChatEntry.h"
#include "Personal/UI/PersonalUIChatFeed.h"
#include "Personal/UI/PersonalUIChatScroll.h"
#include "Personal/UI/PersonalUIChatTarget.h"
#include "Personal/UI/PersonalUIChatWidgets.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIHud.h"

/**
 * The chat tests' setup, shared by PersonalUIChatTests.cpp (build 1: the main window) and PersonalUIChatWindowsTests.cpp (build 2: chat
 * windows 1 to 4, the list, Hide Chat Window Inputs, Minimize, the copy menu).
 * New interface, own chat windows, build 1 (2026-12-03): the feed's rules (serials, the cap of 120, a clear), the scroll rules, the
 * layout at the five steps, and with the UIInteractions setup (a binder from the DAT layout, a session in the world) plus the new
 * interface on: lines to the own log by serial, @clear, the cap, the fill on opening, nothing made on a frame without a change; a send
 * and a command through the own input (the game action as sent), history, a bare /r moved over, stay in chat, the sender click; the focus
 * keys with real Slate key events and their order against his keyboard router; the destination list's choice and its gray rows; the
 * scroll position kept; the expand rule; his main window hidden and back at the switch; and the pictures at every step.
 */
namespace PersonalUIChatTests
{
	namespace Chat = PersonalUIChat;

	inline int32 Css(float V, int32 Step)
	{
		return PersonalUISizes::CssPx(V, Step);
	}

	inline TSharedRef<SWidget> DeskRoot()
	{
		return SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()];
	}

	/** The UIInteractions setup (a game instance with its client and session in the world, the binder from the DAT layout), the new interface on. */
	struct FChatWorld
	{
		static constexpr int32 Player = 0x50000001;
		FString PreviousIni;
		FConfigFile File;
		FString WindowsPath;
		UWorld* World = nullptr;
		UGameInstance* GI = nullptr;
		UACEClientSubsystem* Client = nullptr;
		FACESession* Session = nullptr;
		UACEDatSubsystem* Dat = nullptr;
		UACEUIResourceResolver* Resources = nullptr;
		UACEUIElementManager* Manager = nullptr;
		UACEUICanvasWidget* Canvas = nullptr;
		TSharedPtr<SWidget> CanvasSlate;
		UACEUIGameplayBinder* Binder = nullptr;
		Chat::FSource Source;
		/** "His" rectangle of each chat window (0 the main one), the own window's first place; unset: not known. */
		TOptional<FIntRect> His;
		TOptional<FIntRect> HisNumbered[Chat::NumWindows];
		FString HudPath;
		TArray<TPair<uint32, TArray<uint8>>> Sent;
		bool bOk = false;

		explicit FChatWorld(const TCHAR* Name)
		{
			PreviousIni = GGameUserSettingsIni;
			const FString Base = FPaths::ProjectSavedDir() / TEXT("Automation") / Name;
			GGameUserSettingsIni = Base + TEXT(".ini");
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			ACEInputBindings::Reload();
			WindowsPath = Base + TEXT(".windows.json");
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIWindows::SetSavePathForTests(WindowsPath);
			// The chat windows' state per character (open, minimized) is in the HUD's file: a file of the test's, and no character until a
			// test names one.
			HudPath = Base + TEXT(".hud.json");
			IFileManager::Get().Delete(*HudPath, false, true, true);
			PersonalUIHud::SetSavePathForTests(HudPath);
			PersonalUIHud::ReloadForTests();
			FPersonalUIStyle::SetDataDirForTests(FString());
			const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			GI = NewObject<UGameInstance>(GEngine);
			World->SetGameInstance(GI);
			Context.OwningGameInstance = GI;
			Context.SetCurrentWorld(World);
			GI->Init();
			Client = GI->GetSubsystem<UACEClientSubsystem>();
			Dat = GI->GetSubsystem<UACEDatSubsystem>();
			if (!Client || !Client->GetSession().IsValid() || !Dat || !Dat->LoadDatDirectory(ACETestDatDirectory()))
			{
				return;
			}
			Session = Client->GetSession().Get();
			FPersonalNewInterface::SetInWorldForTests(*Session, Player);
			FACEWorldObject Self;
			Self.Guid = Player;
			Self.Name = TEXT("+Gvbz");
			Self.bIsPlayer = Self.bIsSelf = true;
			Self.ItemType = ACEItemType::Creature;
			FPersonalNewInterface::AddWorldObjectForTests(*Session, Self);
			Resources = NewObject<UACEUIResourceResolver>();
			Resources->Initialize(Dat);
			Manager = NewObject<UACEUIElementManager>();
			Manager->Initialize();
			auto* Layout = NewObject<UACEUILayoutResolver>();
			Layout->Initialize(Dat, Manager);
			if (!Layout->LoadLayout(0x21000005))
			{
				return;
			}
			Canvas = NewObject<UACEUICanvasWidget>();
			Canvas->Initialize();
			Canvas->InitializeCanvas(Manager);
			Canvas->SetResourceResolver(Resources);
			CanvasSlate = Canvas->TakeWidget();
			Binder = NewObject<UACEUIGameplayBinder>();
			Binder->Initialize(Client, Manager, Canvas, nullptr);
			Canvas->SetGameplayBinder(Binder);
			Source.Binder = [this] { return Binder; };
			Source.Resources = [this] { return Resources; };
			Source.Player = []() -> APlayerController* { return nullptr; };
			Source.HisRect = [this](int32 Window, FIntRect& Out)
			{
				const TOptional<FIntRect>& Rect = Window == 0 ? His : HisNumbered[FMath::Clamp(Window, 0, Chat::NumWindows - 1)];
				if (!Rect.IsSet())
				{
					return false;
				}
				Out = Rect.GetValue();
				return true;
			};
			Chat::SetSourceForTests(&Source);
			Chat::ResetForTests();
			PersonalCreatureWatch::SetSentSinkForTests([this](uint32 Action, const TArray<uint8>& Payload) { Sent.Add({Action, Payload}); });
			FPersonalNewInterface::SetActive(true);
			bOk = true;
		}

		~FChatWorld()
		{
			PersonalCreatureWatch::SetSentSinkForTests(nullptr);
			Chat::SetActiveForTests(TOptional<bool>());
			Chat::ResetForTests();
			Chat::SetSourceForTests(nullptr);
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIHud::SetSavePathForTests(FString());
			PersonalUIHud::ReloadForTests();
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
			if (Binder)
			{
				Binder->Shutdown();
			}
			if (Canvas)
			{
				Canvas->SetGameplayBinder(nullptr);
			}
			if (Manager)
			{
				Manager->Shutdown();
			}
			GI->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			GGameUserSettingsIni = PreviousIni;
			ACEInputBindings::Reload();
		}

		/** The own window at a step on a screen, first placed and sized from "his" rectangle. */
		void Show(int32 Step, FIntPoint Screen, FIntRect Rect)
		{
			PersonalUIScale::SetTestStep(Step);
			PersonalUIWindows::Desk().SetScreen(Screen, Step);
			if (PersonalUIWindows::IsOpen(Chat::WindowId))
			{
				PersonalUIWindows::Close(Chat::WindowId, TEXT("test"));
			}
			PersonalUIWindows::Forget(Chat::WindowId);
			His = Rect;
			Chat::SyncForTests();
		}

		/** Chat window N (1 to 4) opened by its state, first placed and sized from "his" rectangle of that window. */
		void ShowWindow(int32 N, FIntRect Rect)
		{
			if (Chat::IsWindowOpen(N))
			{
				Chat::SetWindowOpen(N, false, TEXT("test"));
			}
			PersonalUIWindows::Forget(Chat::WindowIdOf(N));
			HisNumbered[N] = Rect;
			Chat::SetWindowOpen(N, true, TEXT("test"));
			Chat::SyncForTests();
		}

		/** A line through his routing (HandleChatMessage), as the client hands it over. */
		void Line(const FString& Text, int32 Type = ACEChatMessageType::System, const FString& Sender = FString())
		{
			Binder->HandleChatMessage(Text, Sender, Type);
		}

		TConstArrayView<FACEChatDisplayLine> Store(int32 Window = 0) const
		{
			return FPersonalNewInterface::ChatLines(Binder, Window);
		}

		TArray<TPair<uint32, TArray<uint8>>> SentOf(uint32 Action) const
		{
			return Sent.FilterByPredicate([Action](const TPair<uint32, TArray<uint8>>& E) { return E.Key == Action; });
		}
	};

	/** A window with the desk in it: a virtual one for paints and clicks, or a real one (in Slate's window list) for the keyboard. */
	struct FChatScene
	{
		TSharedRef<SWindow> Window;
		FHittestGrid Grid;
		FIntPoint Size;
		bool bReal = false;
		TOptional<FWidgetAndPointer> Handler;

		FChatScene(const TSharedRef<SWidget>& Content, FIntPoint InSize, bool bInReal)
			: Window(bInReal ? TSharedRef<SWindow>(SNew(SWindow).ClientSize(FVector2D(InSize))) : StaticCastSharedRef<SWindow>(SNew(SVirtualWindow).Size(FVector2D(InSize))))
			, Size(InSize)
			, bReal(bInReal)
		{
			Window->SetContent(Content);
			if (bReal)
			{
				FSlateApplication::Get().AddWindow(Window, false);
			}
		}

		~FChatScene()
		{
			if (bReal)
			{
				FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::Cleared);
				FSlateApplication::Get().RequestDestroyWindow(Window);
			}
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
				Pressed.Add(Button);
			}
			return FPointerEvent(0, At, At, Pressed, Button, 0.f, FModifierKeysState());
		}

		static bool IsWindowWidget(const SWidget& Widget)
		{
			return Widget.GetType() == FName(TEXT("SVirtualWindow")) || Widget.GetType() == FName(TEXT("SWindow"));
		}

		/** The widget that takes a left press at a point (null: none, the press goes to the world). */
		TSharedPtr<SWidget> Press(FIntPoint P, FKey Button = EKeys::LeftMouseButton)
		{
			Paint();
			const TArray<FWidgetAndPointer> Path = Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false);
			const FPointerEvent Down = Event(P, Button, true);
			for (const FWidgetAndPointer& Each : Path)
			{
				if (!IsWindowWidget(Each.Widget.Get()) && Each.Widget->OnPreviewMouseButtonDown(Each.Geometry, Down).IsEventHandled())
				{
					// As Slate: a press a widget takes on the way down goes no further (the log's right press on a row).
					Handler.Reset();
					return Each.Widget;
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

		/** One wheel notch at a point; true when a widget took it. */
		bool Wheel(FIntPoint P, float Delta)
		{
			Paint();
			const FVector2D At = FVector2D(P) + FVector2D(0.5, 0.5);
			const FPointerEvent E(0, At, At, TSet<FKey>(), EKeys::Invalid, Delta, FModifierKeysState());
			const TArray<FWidgetAndPointer> Path = Grid.GetBubblePath(At, 0.f, false);
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				if (!IsWindowWidget(Path[I].Widget.Get()) && Path[I].Widget->OnMouseWheel(Path[I].Geometry, E).IsEventHandled())
				{
					Paint();
					return true;
				}
			}
			return false;
		}
	};

	inline FIntPoint Middle(const FIntRect& R)
	{
		return R.Min + R.Size() / 2;
	}

	// --- Pictures (copies of the plugin bar tests' helpers) --------------------------------------------------------------------------

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[FMath::Clamp(Y, 0, H - 1) * W + FMath::Clamp(X, 0, W - 1)]; }
	};

	inline FString PictureDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUIPictures="), Dir) ? Dir : FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI");
	}

	inline bool SavePng(const FString& Path, const FPicture& Picture)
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

	inline FPicture Render(const TSharedRef<SWidget>& Content, FIntPoint Size)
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

	inline FPicture Crop(const FPicture& P, const FIntRect& R)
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

	/** A patterned backdrop standing in for the world (16 px squares in three colors). */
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

	inline FACEChatDisplayLine StoreLine(uint64 Serial)
	{
		FACEChatDisplayLine L;
		L.Serial = Serial;
		L.Text = FString::Printf(TEXT("line %llu"), Serial);
		L.Color = FLinearColor::White;
		return L;
	}

	/** A window's own rows' serials are the feed's and the store's, in order. */
	inline bool RowsMatchStore(const FChatWorld& W, int32 Window = 0)
	{
		const TConstArrayView<FACEChatDisplayLine> Store = W.Store(Window);
		const TArray<Chat::FRow>& Rows = Chat::Rows(Window);
		if (Rows.Num() != Store.Num() || Chat::Feed(Window).Lines.Num() != Store.Num())
		{
			return false;
		}
		for (int32 I = 0; I < Rows.Num(); ++I)
		{
			if (Rows[I].Serial != Store[I].Serial || !Rows[I].Block.IsValid() || Rows[I].Block->GetText().ToString() != Store[I].Text)
			{
				return false;
			}
		}
		return true;
	}
}
#endif
