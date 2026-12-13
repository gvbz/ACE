#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestTextures.h"
#include "Tests/Personal/PersonalUICornerCheck.h"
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
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "Misc/App.h"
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
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"
#include "ACEDatSubsystem.h"
#include "ACETypes.h"
#include "Engine/GameInstance.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACEUIResourceResolver.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBusyCursor.h"
#include "Engine/GameViewportClient.h"
#include "Layout/ArrangedChildren.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIBackpackRig.h"
#include "Personal/UI/PersonalUIBackpackBlink.h"
#include "Personal/UI/PersonalUIBackpackPick.h"
#include "ACECharacterAppearanceComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/PrimitiveComponent.h"
#include "Personal/UI/PersonalUIBackpackSlots.h"
#include "Personal/UI/PersonalUIBackpackModelBox.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Personal/UI/PersonalUIActionDeckHold.h"
#include "Personal/UI/PersonalNewInterfaceSwitch.h"
#include "Mods/ACEPluginSubsystem.h"
#include "ACEOpcodes.h"
#include "Personal/UI/PersonalUISplitWindow.h"
#include "ACECharacterCreation.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "ShaderCompiler.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Tests/Personal/PersonalUIStoneGroundCheck.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISelfRatings.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUISlotGrid.h"
#include "Personal/UI/PersonalUIWorldGate.h"
#include "Widgets/Layout/SConstraintCanvas.h"

namespace PersonalUIBackpackTests
{
	using PersonalUISizes::ESize;

	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	constexpr int32 Player = 0x50000001;

	FPersonalUIBackpackItem Item(int32 Guid, const TCHAR* Tip, int32 Count = 0)
	{
		FPersonalUIBackpackItem Out;
		Out.Guid = Guid;
		Out.Tip = Tip;
		Out.Count = Count;
		Out.IconId = 0x06001000 + (Guid & 0xFF);
		return Out;
	}

	/**
	 * A made-up inventory laid out as the reference: the main backpack with 38 items (stacks of 12, 100 and 35 where the
	 * palette has them), then side packs of 24 slots; the first, "Pack", holds five stacks of 250. Worn: a chest piece, a ring
	 * and a weapon in the reference's places. Burden 210%.
	 */
	FPersonalUIBackpackSnapshot MakeInventory(int32 SidePacks = 5)
	{
		FPersonalUIBackpackSnapshot S;
		S.bValid = true;
		S.Server = TEXT("Test Server");
		S.Character = TEXT("Tester");
		S.PlayerGuid = Player;
		FPersonalUIBackpackPack& Main = S.Packs.AddDefaulted_GetRef();
		Main.Guid = Player;
		Main.bMain = true;
		Main.Name = TEXT("Backpack");
		Main.Slots = 102;
		const TMap<int32, int32> Counts = {{2, 12}, {3, 100}, {5, 35}, {12, 100}, {13, 12}, {16, 35}, {20, 12}, {23, 100}, {26, 35}, {29, 12}, {34, 35}, {35, 100}};
		for (int32 I = 0; I < 38; ++I)
		{
			const int32 Count = Counts.FindRef(I);
			Main.Items.Add(Item(0x80001000 + I, Count ? *FString::Printf(TEXT("%d Healing Potions"), Count) : *FString::Printf(TEXT("Item %d"), I), Count));
		}
		for (int32 P = 0; P < SidePacks; ++P)
		{
			FPersonalUIBackpackPack& Pack = S.Packs.AddDefaulted_GetRef();
			Pack.Guid = 0x80000101 + P;
			Pack.Name = P == 0 ? FString(TEXT("Pack")) : FString::Printf(TEXT("Pack %d"), P + 1);
			Pack.Slots = 24;
			Pack.Icon = Item(Pack.Guid, *Pack.Name);
			const int32 N = P == 0 ? 5 : (P * 5) % 24;
			for (int32 I = 0; I < N; ++I)
			{
				Pack.Items.Add(Item(0x80002000 + P * 100 + I, P == 0 ? TEXT("250 Pyreals") : TEXT("Gem"), P == 0 ? 250 : 0));
			}
		}
		S.Worn.SetNum(PersonalUIBackpack::Places().Num());
		S.Worn[PersonalUIBackpack::FindPlace(TEXT("Chest"))] = Item(0x80003001, TEXT("Chainmail Tunic"));
		S.Worn[PersonalUIBackpack::FindPlace(TEXT("LeftRing"))] = Item(0x80003002, TEXT("Gold Ring"));
		S.Worn[PersonalUIBackpack::FindPlace(TEXT("Weapon"))] = Item(0x80003003, TEXT("Long Sword"));
		S.Capacity = 10000;
		S.Burden = 21000;
		S.ModelHash = 1;
		// As the reference: the three sigil places shown; a place in the column for each side pack and no empty one.
		S.SigilsUnlocked = 7;
		S.PackPlaces = SidePacks;
		return S;
	}

	/** Flat icons for the pictures (the reference's icons are examples and are left out of the comparison). */
	FPersonalUIBackpackArt FlatArt()
	{
		static const FSlateColorBrush IconBrush(FLinearColor(FColor(0x8a, 0x5a, 0x2a)));
		static const FSlateColorBrush MainBrush(FLinearColor(FColor(0x6a, 0x4a, 0x2a)));
		FPersonalUIBackpackArt Art;
		Art.Item = [](const FPersonalUIBackpackItem&) { FPersonalUIBackpackIcons I; I.Icon = &IconBrush; return I; };
		Art.MainPack = [](bool) { FPersonalUIBackpackIcons I; I.Icon = &MainBrush; return I; };
		return Art;
	}

	/** The save file, the made-up inventory and the menu's state of the test, never the developer's. */
	struct FFixture
	{
		FString Path;
		explicit FFixture(const TCHAR* Name)
		{
			Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIBackpack") / Name;
			IFileManager::Get().Delete(*Path, false, true, true);
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIBackpack") / (FString(Name) + TEXT(".windows.json")));
			// After-merge build 1: no page height kept by an earlier run of the test.
			PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
			PersonalUIWindows::Forget(PersonalUIMenu::ConfigPageId);
			PersonalUIBackpack::SetSavePathForTests(Path);
			// Stage D3: no game client for the actions; nothing selected.
			const FPersonalUIBackpackEnv None;
			PersonalUIBackpack::SetEnvForTests(&None);
			// Stage D5: no split box or selection from an earlier test.
			PersonalUITargetBar::Reset();
			PersonalUISplitWindow::Reset();
			PersonalUITargetBar::SetSelectionForTests(TOptional<FPersonalUITargetSelection>());
		}
		~FFixture()
		{
			PersonalUITargetBar::Reset();
			PersonalUISplitWindow::Reset();
			PersonalUITargetBar::SetSelectionForTests(TOptional<FPersonalUITargetSelection>());
			PersonalUIBackpack::SetEnvForTests(nullptr);
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIBackpack::SetSnapshotForTests(nullptr);
			PersonalUIBackpack::SetLiveSourceForTests(nullptr);
			PersonalUIBackpack::SetArtForTests(nullptr);
			PersonalUIBackpack::SetSavePathForTests(FString());
			SPersonalUIBackpackPage::SetTargetTextForTests(FString());
			PersonalUIControls::SetListInPlaceForTests(false);
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
		}
	};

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

	FString Ids(const TArray<int32>& Guids)
	{
		TArray<FString> Out;
		for (int32 G : Guids)
		{
			Out.Add(FString::Printf(TEXT("%08X"), uint32(G)));
		}
		return FString::Join(Out, TEXT(", "));
	}

	/** Hit testing as Slate does it, as in the stage C and D1 tests. */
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

		bool IsOverWheel(FIntPoint P)
		{
			for (const FWidgetAndPointer& Each : PathAt(P))
			{
				if (PersonalUIWheel::UsesWheel(Each.Widget.Get()))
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

		/** A press of a button and its release at the same point, routed as Slate routes them. Returns the widget that took the press. */
		TSharedPtr<SWidget> Click(FIntPoint P, FKey Button = EKeys::LeftMouseButton)
		{
			Paint();
			const TArray<FWidgetAndPointer> Path = PathAt(P);
			const FPointerEvent Down = Event(P, Button);
			for (const FWidgetAndPointer& Each : Path)
			{
				if (!IsWindowWidget(Each.Widget.Get()) && Each.Widget->OnPreviewMouseButtonDown(Each.Geometry, Down).IsEventHandled())
				{
					break;
				}
			}
			TSharedPtr<SWidget> Took;
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				if (!IsWindowWidget(Path[I].Widget.Get()) && Path[I].Widget->OnMouseButtonDown(Path[I].Geometry, Down).IsEventHandled())
				{
					LastHandler = Path[I];
					Took = Path[I].Widget;
					break;
				}
			}
			if (LastHandler.IsSet())
			{
				const FWidgetAndPointer Handler = LastHandler.GetValue();
				LastHandler.Reset();
				Handler.Widget->OnMouseButtonUp(Handler.Geometry, Event(P, Button));
			}
			Paint();
			return Took;
		}

		/** 2026-11-29: a drag in three parts (the press, moves to the widget that took it, the release), routed as Click routes them. */
		TSharedPtr<SWidget> Press(FIntPoint P, FKey Button = EKeys::LeftMouseButton)
		{
			Paint();
			const TArray<FWidgetAndPointer> Path = PathAt(P);
			const FPointerEvent Down = Event(P, Button);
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

		void Move(FIntPoint P)
		{
			if (LastHandler.IsSet())
			{
				LastHandler->Widget->OnMouseMove(LastHandler->Geometry, Event(P, EKeys::LeftMouseButton));
			}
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
	};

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

	TArray<FRefRect> RefRects(const TSharedPtr<FJsonObject>& Object, const FString& Key)
	{
		TArray<FRefRect> Out;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object || !Object->TryGetArrayField(Key, Values))
		{
			return Out;
		}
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
	 * The capitals of a light one-line text (HHHH) in an area, from the drawn glyphs (stage B's measure, as in
	 * PersonalUIMenuWindowTests): the stems' first fully covered row less the covered part above it, and the baseline under the
	 * last row the glyph covers at least half.
	 */
	struct FCaps
	{
		bool bFound = false;
		double Top = 0.0;
		double Bottom = 0.0;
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
		int32 Columns = 0;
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
			++Columns;
		}
		if (Columns > 0)
		{
			Caps.bFound = true;
			Caps.Top = SumTop / Columns;
			Caps.Bottom = SumBottom / Columns;
		}
		return Caps;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Logic (-nullrhi)

// The equipment places, the slots per row, burden's meter and percentage.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackModelTest, "ACE.Personal.UI.Backpack.Model",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackModelTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpack;
	using namespace ACEEquipMask;
	// The 24 places of backpack_rects.json, each with a location of its own.
	TestEqual(TEXT("24 equipment places"), Places().Num(), 24);
	for (const TCHAR* Name : {TEXT("Neck"), TEXT("Trinket"), TEXT("RightWrist"), TEXT("RightRing"), TEXT("Shield"), TEXT("UpperArm"), TEXT("LowerArm"), TEXT("Hand"),
		TEXT("Head"), TEXT("Chest"), TEXT("Abdomen"), TEXT("Sigil1"), TEXT("Sigil2"), TEXT("Sigil3"), TEXT("UpperLeg"), TEXT("LowerLeg"), TEXT("Foot"),
		TEXT("LeftWrist"), TEXT("LeftRing"), TEXT("Weapon"), TEXT("Cloak"), TEXT("Shirt"), TEXT("Pants"), TEXT("Ammo")})
	{
		TestTrue(FString::Printf(TEXT("the place %s"), Name), FindPlace(Name) != INDEX_NONE);
	}
	int64 All = 0;
	for (const FPlace& P : Places())
	{
		TestEqual(FString::Printf(TEXT("%s: its location is no other place's"), P.Name), All & P.Mask, int64(0));
		All |= P.Mask;
	}
	// The client's own panel and (stage D4) the json's names: the left column on screen holds the right wrist and ring.
	TestEqual(TEXT("RightWrist holds the right wrist"), Places()[FindPlace(TEXT("RightWrist"))].Mask, WristWearRight);
	TestEqual(TEXT("RightRing holds the right ring"), Places()[FindPlace(TEXT("RightRing"))].Mask, FingerWearRight);
	TestEqual(TEXT("LeftWrist holds the left wrist"), Places()[FindPlace(TEXT("LeftWrist"))].Mask, WristWearLeft);
	TestEqual(TEXT("LeftRing holds the left ring"), Places()[FindPlace(TEXT("LeftRing"))].Mask, FingerWearLeft);
	TestTrue(TEXT("RightWrist is in the left column"), Places()[FindPlace(TEXT("RightWrist"))].LeftCss == 0);
	// Worn items in their places, as the client's panel matches them.
	TestTrue(TEXT("a shirt shows in Shirt"), WornInPlace(ChestWear | UpperArmWear, ChestWear));
	TestFalse(TEXT("a breastplate does not show in Shirt"), WornInPlace(ChestArmor | ChestWear, ChestWear));
	TestTrue(TEXT("pants show in Pants"), WornInPlace(UpperLegWear | LowerLegWear, UpperLegWear));
	TestFalse(TEXT("leggings do not show in Pants"), WornInPlace(UpperLegArmor | UpperLegWear, UpperLegWear));
	TestTrue(TEXT("a two-handed sword shows in Weapon"), WornInPlace(TwoHanded, Places()[FindPlace(TEXT("Weapon"))].Mask));
	TestTrue(TEXT("a hauberk shows in Chest and UpperArm"), WornInPlace(ChestArmor | UpperArmArmor, ChestArmor) && WornInPlace(ChestArmor | UpperArmArmor, UpperArmArmor));
	TestFalse(TEXT("nothing worn"), WornInPlace(0, HeadWear));
	// Slots per row and rows.
	TestEqual(TEXT("17 slots in a row"), Columns, 17);
	TestEqual(TEXT("102 slots: 6 rows"), RowsFor(102), 6);
	TestEqual(TEXT("24 slots: 2 rows"), RowsFor(24), 2);
	TestEqual(TEXT("0 slots: no row"), RowsFor(0), 0);
	// Burden: the meter's full height is 300%.
	struct FCase
	{
		int32 Burden;
		float Fill;
		const TCHAR* Text;
	};
	for (const FCase& C : {FCase{0, 0.f, TEXT("0%")}, FCase{10000, 1.f / 3.f, TEXT("100%")}, FCase{15000, 0.5f, TEXT("150%")}, FCase{30000, 1.f, TEXT("300%")},
		FCase{45000, 1.f, TEXT("450%")}, FCase{21000, 0.7f, TEXT("210%")}, FCase{9999, 0.3333f, TEXT("99%")}})
	{
		const float Ratio = BurdenRatio(C.Burden, 10000);
		TestTrue(FString::Printf(TEXT("burden %d of 10000: meter %.4f (wanted %.4f)"), C.Burden, BurdenFill(Ratio), C.Fill), FMath::IsNearlyEqual(BurdenFill(Ratio), C.Fill, 1e-3f));
		TestEqual(FString::Printf(TEXT("burden %d of 10000: the percentage"), C.Burden), BurdenText(Ratio), FString(C.Text));
	}
	return true;
}

// Which packs are open: the first time only the main backpack; per character; saved; a pack that is gone.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackOpenPacksTest, "ACE.Personal.UI.Backpack.OpenPacks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackOpenPacksTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using PersonalUIBackpack::FOpenPacks;
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIBackpack/OpenPacks.json");
	IFileManager::Get().Delete(*Path, false, true, true);
	const FPersonalUIBackpackSnapshot S = MakeInventory();
	FOpenPacks Open;
	Open.SetCharacter(FOpenPacks::Key(S.Server, S.Character));
	TestEqual(TEXT("the key: server and character, lower case"), Open.GetCharacter(), FString(TEXT("test server/tester")));
	TestEqual(TEXT("the first time: only the main backpack"), Ids(Open.Blocks(S)), Ids({Player}));
	// Opened in another order than the column's: the blocks follow the column.
	Open.SetOpen(S.Packs[4], true);
	Open.SetOpen(S.Packs[2], true);
	TestEqual(TEXT("the blocks follow the column"), Ids(Open.Blocks(S)), Ids({Player, S.Packs[2].Guid, S.Packs[4].Guid}));
	TestTrue(TEXT("closing the main backpack"), Open.SetOpen(S.Packs[0], false));
	TestFalse(TEXT("closing it again changes nothing"), Open.SetOpen(S.Packs[0], false));
	TestEqual(TEXT("the main backpack closed"), Ids(Open.Blocks(S)), Ids({S.Packs[2].Guid, S.Packs[4].Guid}));
	// Another character starts with only the main backpack; the first keeps its own.
	Open.SetCharacter(FOpenPacks::Key(S.Server, TEXT("Other")));
	TestEqual(TEXT("another character: only the main backpack"), Ids(Open.Blocks(S)), Ids({Player}));
	Open.SetOpen(S.Packs[1], true);
	Open.SetCharacter(FOpenPacks::Key(TEXT("Test Server"), TEXT("TESTER")));
	TestEqual(TEXT("back to the first: its packs (the key ignores case)"), Ids(Open.Blocks(S)), Ids({S.Packs[2].Guid, S.Packs[4].Guid}));
	// Saved and read again (the next login).
	TestTrue(TEXT("saved"), Open.Save(Path));
	FOpenPacks Again;
	TestTrue(TEXT("read again"), Again.Load(Path));
	Again.SetCharacter(FOpenPacks::Key(S.Server, S.Character));
	TestEqual(TEXT("after the next login: the same packs"), Ids(Again.Blocks(S)), Ids({S.Packs[2].Guid, S.Packs[4].Guid}));
	Again.SetCharacter(FOpenPacks::Key(S.Server, TEXT("Other")));
	TestEqual(TEXT("after the next login, the other character: its packs"), Ids(Again.Blocks(S)), Ids({Player, S.Packs[1].Guid}));
	Again.SetCharacter(FOpenPacks::Key(TEXT("Another Server"), S.Character));
	TestEqual(TEXT("the same name on another server: only the main backpack"), Ids(Again.Blocks(S)), Ids({Player}));
	// A pack that is no longer there is dropped.
	Again.SetCharacter(FOpenPacks::Key(S.Server, S.Character));
	FPersonalUIBackpackSnapshot Fewer = S;
	Fewer.Packs.RemoveAt(4);
	TestEqual(TEXT("a pack gone: no block for it"), Ids(Again.Blocks(Fewer)), Ids({S.Packs[2].Guid}));
	TestTrue(TEXT("a pack gone: dropped from the open packs"), Again.DropMissing(Fewer));
	TestFalse(TEXT("dropped once"), Again.DropMissing(Fewer));
	TestEqual(TEXT("it comes back closed"), Ids(Again.Blocks(S)), Ids({S.Packs[2].Guid}));
	FPersonalUIBackpackSnapshot NotInWorld;
	TestFalse(TEXT("no character in the world: nothing is dropped"), Again.DropMissing(NotInWorld));
	IFileManager::Get().Delete(*Path, false, true, true);
	return true;
}

// The page on a made-up inventory: blocks, slots, counts, tooltips, gems, burden; what a change builds; nothing acts on a press.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackPageTest, "ACE.Personal.UI.Backpack.Page",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackPageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("Page.json"));
	PersonalUIScale::SetTestStep(100);
	const FPersonalUIBackpackSnapshot S = MakeInventory();
	PersonalUIBackpack::SetSnapshotForTests(&S);

	// A page in a main menu window on Backpack.
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 1000);
	D.SetScreen(Screen, 100);
	FHitScene Scene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
	const FString Id = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
	D.MoveTo(Id, FIntPoint(100, 100));
	Scene.Paint();
	TArray<TSharedRef<SPersonalUIBackpackPage>> Pages = PersonalUIBackpack::Pages();
	if (!TestTrue(TEXT("a Backpack page"), Pages.Num() >= 1))
	{
		return false;
	}
	const TSharedRef<SPersonalUIBackpackPage> Page = Pages.Last();
	const int32 NumPages = Pages.Num();
	TestTrue(TEXT("the page is in the window's page"), RectOf(PersonalUIMenu::FindWidget(Id)->GetPage()) == RectOf(Page));
	// Every window on Backpack shows the same page: only one window per section and page.
	TestEqual(TEXT("a second Backpack window brings the first to the front"), PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, Id, TEXT("test")), Id);
	TestEqual(TEXT("no other Backpack page made"), PersonalUIBackpack::Pages().Num(), NumPages);

	// The first time only the main backpack, with its 102 slots, stacks with their counts.
	TestEqual(TEXT("the first time: the main backpack's block"), Ids(Page->GetBlocks()), Ids({Player}));
	TestEqual(TEXT("its heading"), Page->GetBlockName(Player), FString(TEXT("Backpack")));
	TestEqual(TEXT("its slots"), Page->NumBlockSlots(Player), 102);
	TestEqual(TEXT("a stack's count"), Page->GetBlockSlotCount(Player, 2), 12);
	TestEqual(TEXT("a stack's count"), Page->GetBlockSlotCount(Player, 3), 100);
	TestEqual(TEXT("a single item: no count"), Page->GetBlockSlotCount(Player, 4), 0);
	TestEqual(TEXT("an empty slot: no count"), Page->GetBlockSlotCount(Player, 60), 0);
	TestEqual(TEXT("the column: the main backpack and five packs"), Page->NumPackSlots(), 6);
	TestTrue(TEXT("the main backpack's meter: 38 of 102"), FMath::IsNearlyEqual(Page->GetPackFill(0), 38.f / 102.f, 1e-4f));
	TestTrue(TEXT("a pack's meter: how full it is (5 of 24)"), FMath::IsNearlyEqual(Page->GetPackFill(1), 5.f / 24.f, 1e-4f));
	TestEqual(TEXT("burden 210%"), Page->GetBurdenText(), FString(TEXT("210%")));
	TestTrue(TEXT("the meter at 70%"), FMath::IsNearlyEqual(Page->GetBurdenFill(), 0.7f, 1e-3f));
	// Ratings: four rows since 2026-11-27 (gvbz: Health removed), in this order.
	{
		const TArray<FString> Expected = {TEXT("Damage"), TEXT("Damage Resist"), TEXT("Critical Damage"), TEXT("Critical Damage Reduction")};
		TestEqual(TEXT("Ratings: four rows"), SPersonalUIBackpackPage::RatingNames().Num(), Expected.Num());
		for (int32 I = 0; I < Expected.Num() && I < SPersonalUIBackpackPage::RatingNames().Num(); ++I)
		{
			TestEqual(FString::Printf(TEXT("Ratings row %d"), I + 1), FString(SPersonalUIBackpackPage::RatingNames()[I]), Expected[I]);
		}
		TestFalse(TEXT("Ratings: no Health"), SPersonalUIBackpackPage::RatingNames().Contains(TEXT("Health")));
		TestTrue(TEXT("Ratings: a row for each"), Page->GetRatingRow(3).IsValid() && !Page->GetRatingRow(4).IsValid());
	}
	for (int32 I = 0; I < SPersonalUIBackpackPage::RatingNames().Num(); ++I)
	{
		TestEqual(FString::Printf(TEXT("%s: an en dash (before the first answer)"), SPersonalUIBackpackPage::RatingNames()[I]), Page->GetRatingValueText(I), FString::Chr(TCHAR(0x2013)));
	}
	// After-merge build 1: the rows show the totals of the appraisal of oneself, set in place when it comes; a total the server leaves
	// out (0) shows 0.
	{
		constexpr int32 Self = 0x50000001;
		PersonalUISelfRatings::SetTestMode(true, Self);
		ON_SCOPE_EXIT { PersonalUISelfRatings::SetTestMode(false); };
		Scene.Paint();
		TestEqual(TEXT("Ratings: still the dash before an answer"), Page->GetRatingValueText(0), FString::Chr(TCHAR(0x2013)));
		FACEAppraisalInfo Info;
		Info.ObjectGuid = Self;
		Info.bIsCreature = true;
		Info.DamageRating = 4;
		Info.CritDamageRating = 2;
		Info.DamageResistRating = 3;
		const TSharedPtr<SWidget> Before = Page->GetRatingValue(0);
		PersonalUISelfRatings::HandleAppraisal(Info, Self);
		Scene.Paint();
		const TArray<FString> Rows = {TEXT("4"), TEXT("3"), TEXT("2"), TEXT("0")};
		for (int32 I = 0; I < Rows.Num(); ++I)
		{
			TestEqual(FString::Printf(TEXT("Ratings: %s"), SPersonalUIBackpackPage::RatingNames()[I]), Page->GetRatingValueText(I), Rows[I]);
		}
		TestTrue(TEXT("Ratings: set in place (the same widget)"), Page->GetRatingValue(0) == Before);
	}

	// Gems, each with its name as a one-line tooltip. Stage D3: with no target, no vendor and no player selected, only the two
	// toggles are available (Show Protected Items, Pack Window) and Sort; every other gem is drawn not available and does nothing.
	{
		const TArray<TSharedPtr<SPersonalUIGem>> Gems = Page->GetAllGems();
		TestEqual(TEXT("gems: 2 on Ratings, Select Target, 5 large, 2 on the block"), Gems.Num(), 10);
		TArray<FString> Names;
		for (const TSharedPtr<SPersonalUIGem>& Gem : Gems)
		{
			const FString Name = Page->TipFor(Gem);
			// Stage D4: Pack Window is a toggle too.
			const bool bAvailable = Name == TEXT("Show Protected Items") || Name == TEXT("Pack Window") || Name == TEXT("Sort by: Item Type") || Name == TEXT("Auto Combine") || Name == TEXT("Recharge Equipment") || Name == TEXT("Autopack") || Name == TEXT("Global Inventory");
			TestEqual(Name + TEXT(": available or not"), Gem->IsEnabled(), bAvailable);
			TestEqual(Name + TEXT(": its body"), Gem->GetBodyName().ToString().EndsWith(TEXT("disabled")), !bAvailable);
			Names.Add(Name);
		}
		TestEqual(TEXT("the gems' tooltips"), FString::Join(Names, TEXT(", ")),
			FString(TEXT("Auto Combine, Recharge Equipment, Select Target, Autopack, Global Inventory, Give Selected, Give All, Show Protected Items, Sort by: Item Type, Pack Window")));
		const int32 Before = PersonalUIBackpack::OpenPacks().Blocks(S).Num();
		for (const TSharedPtr<SPersonalUIGem>& Gem : Gems)
		{
			if (!Gem->IsEnabled())
			{
				Gem->Click();
			}
		}
		TestEqual(TEXT("a gem not available does nothing"), PersonalUIBackpack::OpenPacks().Blocks(S).Num(), Before);
		TestFalse(TEXT("a gem not available starts nothing"), PersonalUIBackpack::IsBusy());
	}
	// Tooltips on items: what the client's retail tooltip shows (a stack with its size; a worn item, its name).
	TestEqual(TEXT("a pack item's tooltip"), Page->TipFor(Page->GetBlockSlot(Player, 2)), FString(TEXT("12 Healing Potions")));
	TestEqual(TEXT("an empty slot: no tooltip"), Page->TipFor(Page->GetBlockSlot(Player, 60)), FString());
	TestEqual(TEXT("a worn item's tooltip"), Page->TipFor(Page->GetPlaceSlot(PersonalUIBackpack::FindPlace(TEXT("Chest")))), FString(TEXT("Chainmail Tunic")));
	TestEqual(TEXT("an empty place: no tooltip"), Page->TipFor(Page->GetPlaceSlot(PersonalUIBackpack::FindPlace(TEXT("Head")))), FString());
	TestTrue(TEXT("a tooltip opens"), Page->ShowTipFor(Page->GetBlockSlot(Player, 2)) && Page->GetOpenTipText() == TEXT("12 Healing Potions"));
	Page->CloseTip();

	// Clicks on the packs column open and close blocks, in the column's order, and are saved.
	auto ClickPack = [&](int32 Index)
	{
		Scene.Paint();
		return Scene.Click(RectOf(Page->GetPackSlot(Index)).Min + FIntPoint(10, 10));
	};
	ClickPack(4);
	ClickPack(2);
	TestEqual(TEXT("two packs opened: the blocks in the column's order"), Ids(Page->GetBlocks()), Ids({Player, S.Packs[2].Guid, S.Packs[4].Guid}));
	TestEqual(TEXT("a side pack's block: 24 slots"), Page->NumBlockSlots(S.Packs[2].Guid), 24);
	TestEqual(TEXT("its heading: the pack's name"), Page->GetBlockName(S.Packs[2].Guid), FString(TEXT("Pack 2")));
	TestEqual(TEXT("gems: two more per block"), Page->GetAllGems().Num(), 14);
	ClickPack(0);
	TestEqual(TEXT("the main backpack closed"), Ids(Page->GetBlocks()), Ids({S.Packs[2].Guid, S.Packs[4].Guid}));
	{
		PersonalUIBackpack::FOpenPacks Saved;
		Saved.Load(PersonalUIBackpack::SavePath());
		Saved.SetCharacter(PersonalUIBackpack::FOpenPacks::Key(S.Server, S.Character));
		TestEqual(TEXT("saved in the file"), Ids(Saved.Blocks(S)), Ids({S.Packs[2].Guid, S.Packs[4].Guid}));
	}
	// No pack open: an empty list. Every pack open: the list scrolls; the wheel over it is the list's.
	ClickPack(2);
	ClickPack(4);
	TestEqual(TEXT("no pack open: no block"), Page->GetBlocks().Num(), 0);
	TestFalse(TEXT("no pack open: nothing to scroll"), Page->GetScrollBox()->IsNeeded());
	for (int32 I = 0; I < 6; ++I)
	{
		ClickPack(I);
	}
	Scene.Paint();
	TestEqual(TEXT("every pack open: six blocks"), Page->GetBlocks().Num(), 6);
	TestTrue(TEXT("every pack open: the list scrolls"), Page->GetScrollBox()->IsNeeded());
	const FIntPoint InList = RectOf(Page->GetScrollBox()).Min + FIntPoint(100, 100);
	TestTrue(TEXT("the wheel over the list is the list's (no camera zoom)"), Scene.IsOverWheel(InList));
	{
		const float Before = Page->GetScrollBox()->GetOffsetPx();
		FPointerEvent Wheel(0, FVector2D(InList), FVector2D(InList), TSet<FKey>(), EKeys::MouseWheelAxis, -1.f, FModifierKeysState());
		Page->GetScrollBox()->OnMouseWheel(Page->GetScrollBox()->GetPaintSpaceGeometry(), Wheel);
		TestTrue(TEXT("a wheel notch down scrolls the list"), Page->GetScrollBox()->GetOffsetPx() > Before);
	}
	for (int32 I = 1; I < 6; ++I)
	{
		ClickPack(I);
	}
	TestEqual(TEXT("back to the main backpack alone"), Ids(Page->GetBlocks()), Ids({Player}));

	// A press on an item, a worn item or the model does not reach the world and builds nothing (stage D3: a press on an item
	// selects it; the outlines are drawn from the selection, not built).
	{
		Scene.Paint();
		const TArray<int32> Blocks = Page->GetBlocks();
		const SPersonalUIBackpackPage::FStats Before = Page->GetStats();
		for (const TPair<FString, FIntPoint>& At : {
			TPair<FString, FIntPoint>(TEXT("a pack item"), RectOf(Page->GetBlockSlot(Player, 2)).Min + FIntPoint(20, 20)),
			TPair<FString, FIntPoint>(TEXT("an empty slot"), RectOf(Page->GetBlockSlot(Player, 60)).Min + FIntPoint(20, 20)),
			TPair<FString, FIntPoint>(TEXT("a worn item"), RectOf(Page->GetPlaceSlot(PersonalUIBackpack::FindPlace(TEXT("Chest")))).Min + FIntPoint(20, 20)),
			TPair<FString, FIntPoint>(TEXT("an empty place"), RectOf(Page->GetPlaceSlot(PersonalUIBackpack::FindPlace(TEXT("Head")))).Min + FIntPoint(20, 20)),
			TPair<FString, FIntPoint>(TEXT("the model"), RectOf(Page->GetModelBox()).Min + FIntPoint(90, 120))})
		{
			for (const FKey& Button : {EKeys::LeftMouseButton, EKeys::RightMouseButton})
			{
				const FString What = At.Key + (Button == EKeys::LeftMouseButton ? TEXT(", left press") : TEXT(", right press"));
				TestTrue(What + TEXT(": over the window's piece (no world click)"), Scene.IsOverPiece(At.Value));
				Scene.Click(At.Value, Button);
				TestEqual(What + TEXT(": the blocks are as before"), Ids(Page->GetBlocks()), Ids(Blocks));
				TestEqual(What + TEXT(": nothing built again"), Page->GetStats().Slots + Page->GetStats().Column + Page->GetStats().Worn, Before.Slots + Before.Column + Before.Worn);
			}
		}
		// Stage D3 1b: the empty place pressed after the worn item clears the selection (as an empty pack slot does).
		TestTrue(TEXT("the empty place pressed after the worn item cleared the selection"), PersonalUIBackpack::Selection().IsEmpty());
		Page->CloseTip();
		PersonalUIBackpack::Selection().Clear();
	}

	// A change builds only what changed.
	{
		auto Show = [&](const FPersonalUIBackpackSnapshot& Next) { PersonalUIBackpack::SetSnapshotForTests(&Next); };
		FPersonalUIBackpackSnapshot Next = S;
		SPersonalUIBackpackPage::FStats Was = Page->GetStats();
		Next.Packs[0].Items[2].Count = 11;
		Next.Packs[0].Items[2].Tip = TEXT("11 Healing Potions");
		Show(Next);
		SPersonalUIBackpackPage::FStats Now = Page->GetStats();
		TestEqual(TEXT("a stack used: one slot built"), Now.Slots - Was.Slots, 1);
		TestEqual(TEXT("a stack used: no block, column, worn place or burden built"), (Now.Blocks - Was.Blocks) + (Now.Column - Was.Column) + (Now.Worn - Was.Worn) + (Now.Burden - Was.Burden), 0);
		TestEqual(TEXT("a stack used: its new count"), Page->GetBlockSlotCount(Player, 2), 11);
		TestEqual(TEXT("a stack used: its new tooltip"), Page->TipFor(Page->GetBlockSlot(Player, 2)), FString(TEXT("11 Healing Potions")));

		Was = Now;
		Next.Packs[0].Items.Add(Item(0x80009001, TEXT("Picked Up")));
		Show(Next);
		Now = Page->GetStats();
		TestEqual(TEXT("an item picked up: one slot built"), Now.Slots - Was.Slots, 1);
		TestEqual(TEXT("an item picked up: the column (how full) again"), Now.Column - Was.Column, 1);
		TestEqual(TEXT("an item picked up: no block built"), Now.Blocks - Was.Blocks, 0);

		Was = Now;
		const FPersonalUIBackpackItem Moved = Next.Packs[0].Items[0];
		Next.Packs[0].Items.RemoveAt(0);
		Next.Packs[0].Items.Add(Moved);
		Show(Next);
		Now = Page->GetStats();
		TestEqual(TEXT("an item moved to the end: every slot after it built"), Now.Slots - Was.Slots, 39);
		TestEqual(TEXT("an item moved: the column as before"), Now.Column - Was.Column, 0);

		Was = Now;
		const int32 Head = PersonalUIBackpack::FindPlace(TEXT("Head"));
		Next.Worn[Head] = Item(0x80003004, TEXT("Helm"));
		Next.ModelHash = 2;
		Show(Next);
		Now = Page->GetStats();
		TestEqual(TEXT("an item worn: one place built"), Now.Worn - Was.Worn, 1);
		TestEqual(TEXT("an item worn: the model drawn again"), Now.Model - Was.Model, 1);
		TestEqual(TEXT("an item worn: no slot built"), Now.Slots - Was.Slots, 0);
		TestEqual(TEXT("the worn item's tooltip"), Page->TipFor(Page->GetPlaceSlot(Head)), FString(TEXT("Helm")));

		Was = Now;
		Next.Burden = 30000;
		Show(Next);
		Now = Page->GetStats();
		TestEqual(TEXT("burden changed: burden built"), Now.Burden - Was.Burden, 1);
		TestEqual(TEXT("burden changed: nothing else"), (Now.Slots - Was.Slots) + (Now.Worn - Was.Worn) + (Now.Column - Was.Column), 0);
		TestEqual(TEXT("burden 300%"), Page->GetBurdenText(), FString(TEXT("300%")));

		Was = Now;
		Next.Packs.RemoveAt(5);
		Show(Next);
		Now = Page->GetStats();
		TestEqual(TEXT("a pack removed: the column again"), Now.Column - Was.Column, 1);
		TestEqual(TEXT("a pack removed: the column has five places"), Page->NumPackSlots(), 5);
		TestEqual(TEXT("a pack removed: no slot built"), Now.Slots - Was.Slots, 0);

		Was = Now;
		Show(Next);
		Now = Page->GetStats();
		TestEqual(TEXT("the same snapshot again: nothing built"), (Now.Slots - Was.Slots) + (Now.Blocks - Was.Blocks) + (Now.Column - Was.Column) + (Now.Worn - Was.Worn) + (Now.Burden - Was.Burden) + (Now.Layouts - Was.Layouts), 0);
	}
	return true;
}

// The game's pictures the page uses, from the retail DAT files: the main backpack (its ground and the open and closed bag) and
// every equipment place's empty-slot symbol.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackGameArtTest, "ACE.Personal.UI.Backpack.GameArt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackGameArtTest::RunTest(const FString& Parameters)
{
	UACEDatSubsystem* Dat = NewObject<UACEDatSubsystem>(NewObject<UGameInstance>());
	if (!Dat->LoadDatDirectory(ACETestDatDirectory()))
	{
		AddInfo(TEXT("No retail DAT files on this computer: skipped."));
		return true;
	}
	UACEUIResourceResolver* R = NewObject<UACEUIResourceResolver>();
	R->Initialize(Dat);
	AddInfo(FString::Printf(TEXT("Container background id 0x%08X"), R->ResolveItemBackgroundId(uint32(ACEItemType::Container))));
	TestNotNull(TEXT("the main backpack's ground (the container background)"), R->ResolveItemBackground(uint32(ACEItemType::Container), 0));
	TestNotNull(TEXT("the main backpack, open (0x06004CF8)"), R->ResolveIconTexture(0x06004CF8u));
	TestNotNull(TEXT("the main backpack, closed (0x06004CF7)"), R->ResolveIconTexture(0x06004CF7u));
	// The pictures as files, to look at.
	for (const TPair<FString, UTexture2D*>& Each : {TPair<FString, UTexture2D*>(TEXT("main_ground"), R->ResolveItemBackground(uint32(ACEItemType::Container), 0)),
		TPair<FString, UTexture2D*>(TEXT("main_open"), R->ResolveIconTexture(0x06004CF8u)), TPair<FString, UTexture2D*>(TEXT("main_closed"), R->ResolveIconTexture(0x06004CF7u)),
		TPair<FString, UTexture2D*>(TEXT("empty_head"), R->ResolveIconTexture(0x06006D7Fu))})
	{
		UTexture2D* T = Each.Value;
		FTexturePlatformData* Data = T ? T->GetPlatformData() : nullptr;
		if (!Data || Data->Mips.Num() == 0 || T->GetPixelFormat() != PF_B8G8R8A8)
		{
			AddInfo(FString::Printf(TEXT("%s: no CPU pixels to save (format %d)"), *Each.Key, T ? int32(T->GetPixelFormat()) : -1));
			continue;
		}
		FTexture2DMipMap& Mip = Data->Mips[0];
		const void* Raw = Mip.BulkData.LockReadOnly();
		if (!Raw)
		{
			AddInfo(Each.Key + TEXT(": no CPU pixels to save"));
			continue;
		}
		PersonalUIBackpackTests::FPicture P;
		P.W = Mip.SizeX;
		P.H = Mip.SizeY;
		P.Pixels.SetNumUninitialized(P.W * P.H);
		FMemory::Memcpy(P.Pixels.GetData(), Raw, P.W * P.H * 4);
		Mip.BulkData.Unlock();
		int32 Opaque = 0;
		for (const FColor& C : P.Pixels)
		{
			Opaque += C.A > 128 ? 1 : 0;
		}
		AddInfo(FString::Printf(TEXT("%s: %dx%d, %d opaque pixels"), *Each.Key, P.W, P.H, Opaque));
		PersonalUIBackpackTests::SavePng(PersonalUIBackpackTests::PictureDir() / TEXT("Backpack/GameArt") / (Each.Key + TEXT(".png")), P);
	}
	for (const PersonalUIBackpack::FPlace& Place : PersonalUIBackpack::Places())
	{
		TestNotNull(FString::Printf(TEXT("%s: its empty-slot symbol 0x%08X"), Place.Name, Place.EmptyIconDid), R->ResolveIconTexture(Place.EmptyIconDid));
	}
	// The page drawn with the game's pictures: the main backpack shows the open bag on its ground, an empty place its symbol.
	if (!GUsingNullRHI && FApp::CanEverRender())
	{
		using namespace PersonalUIBackpackTests;
		FPersonalUIStyle::SetDataDirForTests(FString());
		PersonalUIScale::SetTestStep(100);
		ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); PersonalUIScale::ResetForTests(); };
		const FPersonalUIBackpackArt GameArt = PersonalUIBackpack::MakeArt([R] { return R; });
		{
			const FPersonalUIBackpackIcons Main = GameArt.MainPack(true);
			TestTrue(TEXT("the art gives the main backpack's ground"), Main.Under != nullptr);
			TestTrue(TEXT("the art gives the open bag"), Main.Icon != nullptr);
			TestTrue(TEXT("the art gives an empty place's symbol"), GameArt.EmptyPlace(0) != nullptr);
		}
		const TSharedRef<SPersonalUIBackpackPage> Page = SNew(SPersonalUIBackpackPage).Art(GameArt);
		Page->Show(MakeInventory(), {Player});
		const FIntPoint Size(Css(SPersonalUIBackpackPage::WidthCss, 100), Css(SPersonalUIBackpackPage::HeightCss, 100));
		const TSharedRef<SWidget> Root = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)] + SOverlay::Slot()[SNew(SPersonalUIScaler)[Page]];
		Render(Root, Size);
		const FPicture Shot = Render(Root, Size);
		SavePng(PictureDir() / TEXT("Backpack/GameArt/page_with_game_art.png"), Shot);
		auto CountBag = [&Shot](const FIntRect& R)
		{
			// The bag's orange brown: red clearly over green over blue.
			int32 N = 0;
			for (int32 Y = R.Min.Y + 3; Y < R.Max.Y - 3; ++Y)
			{
				for (int32 X = R.Min.X + 3; X < R.Max.X - 3; ++X)
				{
					const FColor C = Shot.At(X, Y);
					N += C.R > 120 && C.R > C.G + 25 && C.G > C.B + 15 ? 1 : 0;
				}
			}
			return N;
		};
		const FIntRect Main = RectOf(Page->GetPackSlot(0));
		const int32 Bag = CountBag(Main);
		TestTrue(FString::Printf(TEXT("the main backpack's slot shows the bag (%d bag-colored pixels in %dx%d)"), Bag, Main.Width(), Main.Height()), Bag > Main.Area() / 8);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pictures (-RenderOffscreen)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackPicturesTest, "ACE.Personal.UI.Backpack.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("Pictures.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIControls::SetListInPlaceForTests(true);
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	const FString Out = PictureDir() / TEXT("Backpack");
	TSharedPtr<FJsonObject> Rects;
	{
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/backpack_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/backpack_rects.json) are not on this computer: pictures only."));
			Rects.Reset();
		}
	}
	TArray<FString> Summary;
	Summary.Add(TEXT("Picture | step | worst rect (px, element) | pixels outside item icons, gems, the model's inside, text and the scrollbar's handle: mean, share > 24 | sizes"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUIMenu::CloseAll(TEXT("test"));
		for (int32 N = 1; N <= 4; ++N)
		{
			PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
		}
		D.Options = FPersonalUIDeskOptions();
		const FIntPoint Screen(Css(1200.f, Step), Css(1000.f, Step));
		D.SetScreen(Screen, Step);
		const int32 M = Css(48.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];

		// The made-up inventory with the main backpack and "Pack" open, as the reference; nine places in the column as the
		// reference draws (stage D2 check: retail's empty pack places).
		FPersonalUIBackpackSnapshot S = MakeInventory();
		S.PackPlaces = 8;
		{
			PersonalUIBackpack::FOpenPacks& Open = PersonalUIBackpack::OpenPacks();
			Open.SetCharacter(PersonalUIBackpack::FOpenPacks::Key(S.Server, S.Character));
			for (const FPersonalUIBackpackPack& Pack : S.Packs)
			{
				Open.SetOpen(Pack, Pack.bMain || Pack.Guid == S.Packs[1].Guid);
			}
		}
		SPersonalUIBackpackPage::SetTargetTextForTests(FString());
		PersonalUIBackpack::SetSnapshotForTests(&S);
		const FString Id = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
		D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
		Render(Root, Screen);
		const TSharedRef<SPersonalUIBackpackPage> Page = PersonalUIBackpack::Pages().Last();
		const FPicture Picture = Render(Root, Screen);
		const FIntRect WindowRect = D.Rect(Id);
		const FIntPoint Origin = WindowRect.Min - FIntPoint(M, M);
		const FPicture Client = Crop(Picture, FIntRect(Origin, WindowRect.Max + FIntPoint(M, M)));
		const FString Base = Out / FString::Printf(TEXT("%d/Backpack_Page"), Step);
		SavePng(Base + TEXT(".png"), Client);
		auto Local = [&Origin](const FIntRect& R) { return FIntRect(R.Min - Origin, R.Max - Origin); };

		// The pieces' places, by the json's names, from the picture's top left.
		TArray<TPair<FString, FIntRect>> Pieces;
		auto Add = [&](const FString& Key, const TSharedPtr<SWidget>& Widget) { Pieces.Add({Key, Local(RectOf(Widget))}); };
		Pieces.Add({TEXT("window"), Local(WindowRect)});
		Add(TEXT("body"), PersonalUIMenu::FindWidget(Id)->GetPage());
		Add(TEXT("model"), Page->GetModelBox());
		for (int32 I = 0; I < PersonalUIBackpack::Places().Num(); ++I)
		{
			Add(FString(TEXT("equipment.")) + PersonalUIBackpack::Places()[I].Name, Page->GetPlace(I));
		}
		Add(TEXT("ratings_heading"), Page->GetRatingsHeading());
		for (int32 I = 0; I < 2; ++I)
		{
			Add(FString::Printf(TEXT("ratings_gems %d"), I + 1), Page->GetRatingsHeading()->GetGems()[I]);
		}
		for (int32 I = 0; I < SPersonalUIBackpackPage::RatingNames().Num(); ++I)
		{
			Add(FString::Printf(TEXT("ratings_rows %d"), I + 1), Page->GetRatingRow(I));
		}
		Add(TEXT("burden_meter"), Page->GetBurdenMeter());
		Add(TEXT("target_gem"), Page->GetTargetGem());
		Add(TEXT("target_box"), Page->GetTargetBox());
		// Autopack (2026-12-08): the reference has the four gems of before at the same places (now the second to the fifth); the
		// Autopack gem is one pitch (48 css px) left of them, checked below.
		for (int32 I = 1; I < 5; ++I)
		{
			Add(FString::Printf(TEXT("large_gems %d"), I), Page->GetLargeGem(I));
		}
		TestTrue(At + TEXT(": the Autopack gem one pitch left of Global Inventory, level with it"),
			RectOf(Page->GetLargeGem(0)) == FIntRect(RectOf(Page->GetLargeGem(1)).Min - FIntPoint(Css(48.f, Step), 0), RectOf(Page->GetLargeGem(1)).Max - FIntPoint(Css(48.f, Step), 0)));
		for (int32 I = 0; I < Page->NumColumnPlaces(); ++I)
		{
			Add(FString::Printf(TEXT("packs_column %d"), I + 1), Page->GetColumnPlace(I));
		}
		Add(TEXT("pack_list"), Page->GetScrollBox());
		Add(TEXT("scrollbar"), Page->GetScrollBox()->GetBar());
		// Text: the json has the value's and the percentage's ink boxes; reported, not strict (font engines differ).
		TArray<TPair<FString, FIntRect>> TextPieces;
		for (int32 I = 0; I < 5; ++I)
		{
			TextPieces.Add({FString::Printf(TEXT("ratings_values %d"), I + 1), Local(RectOf(Page->GetRatingValue(I)))});
		}
		TextPieces.Add({TEXT("burden_value"), Local(RectOf(Page->GetBurdenValue()))});
		const TArray<int32> Blocks = Page->GetBlocks();
		TestEqual(At + TEXT(": two blocks, the main backpack and Pack"), Ids(Blocks), Ids({Player, S.Packs[1].Guid}));

		FPicture Reference;
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		if (PersonalUIWholePicture::Compared(Step))
		{
			// The slots of the made-up items, as the pixels at 100% leave them out below.
			TArray<FIntRect> MadeUp;
			auto Slot = [&](const TSharedPtr<SWidget>& Widget, int32 Grow) { const FIntRect R = Local(RectOf(Widget)); MadeUp.Add(FIntRect(R.Min - FIntPoint(Grow, Grow), R.Max + FIntPoint(Grow, Grow))); };
			for (int32 I = 0; I < PersonalUIBackpack::Places().Num(); ++I)
			{
				Slot(Page->GetPlace(I), 1);
			}
			for (int32 I = 0; I < Page->NumPackSlots(); ++I)
			{
				Slot(Page->GetPackSlot(I), 3);
			}
			for (const int32 Block : Blocks)
			{
				for (int32 I = 0; I < S.FindPack(Block)->Items.Num(); ++I)
				{
					Slot(Page->GetBlockSlot(Block, I), 2);
				}
			}
			PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, TEXT("Backpack_Page"), Client, Base, MadeUp);
		}
		if (PersonalUIWholePicture::At(Step))
		{
			// Plan 48 fixes: no palette rectangles at this step.
		}
		else if (!Rects || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/Backpack_Page.png"), Step), Reference)
			|| !Rects->TryGetObjectField(FString::FromInt(Step), StepObject))
		{
			AddInfo(At + TEXT(": no reference"));
		}
		else
		{
			SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
			const TSharedPtr<FJsonObject>& Ref = *StepObject;
			const TSharedPtr<FJsonObject>* EquipObject = nullptr;
			Ref->TryGetObjectField(TEXT("equipment"), EquipObject);
			double Worst = 0.0;
			FString WorstPiece;
			auto Check = [&](const FString& Name, const FIntRect& C, const FRefRect& R, bool bStrict)
			{
				const double Diffs[] = {C.Min.X - R.X, C.Min.Y - R.Y, C.Width() - R.W, C.Height() - R.H};
				double Largest = 0.0;
				for (const double V : Diffs)
				{
					Largest = FMath::Max(Largest, FMath::Abs(V));
				}
				const FString Text = FString::Printf(TEXT("%s: %s within 2 px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, *Name, C.Min.X, C.Min.Y, C.Width(), C.Height(), R.X, R.Y, R.W, R.H);
				if (bStrict && Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Name;
				}
				if (bStrict)
				{
					TestTrue(Text, Largest <= 2.0);
				}
				else if (Largest > 2.0)
				{
					AddInfo(Text);
				}
			};
			for (const TPair<FString, FIntRect>& Piece : Pieces)
			{
				FString Key = Piece.Key, Index;
				int32 N = 0;
				if (Piece.Key.Split(TEXT(" "), &Key, &Index))
				{
					N = FCString::Atoi(*Index) - 1;
				}
				TArray<FRefRect> R;
				if (Key.StartsWith(TEXT("equipment.")))
				{
					R = EquipObject ? RefRects(*EquipObject, Key.RightChop(10)) : TArray<FRefRect>();
				}
				else
				{
					R = RefRects(Ref, Key);
				}
				if (TestTrue(At + TEXT(": the reference has ") + Piece.Key, R.IsValidIndex(N)))
				{
					Check(Piece.Key, Piece.Value, R[N], true);
				}
			}
			for (const TPair<FString, FIntRect>& Piece : TextPieces)
			{
				FString Key = Piece.Key, Index;
				int32 N = 0;
				if (Piece.Key.Split(TEXT(" "), &Key, &Index))
				{
					N = FCString::Atoi(*Index) - 1;
				}
				const TArray<FRefRect> R = RefRects(Ref, Key);
				if (R.IsValidIndex(N))
				{
					// The text's right end (the json gives the ink's box; the client's box is the line's).
					const FRefRect& RR = R[N];
					const double RightDiff = Piece.Value.Max.X - (RR.X + RR.W);
					const FString Text = FString::Printf(TEXT("%s: %s, the text's right end within 2 px (client %d, reference %.2f)"), *At, *Piece.Key, Piece.Value.Max.X, RR.X + RR.W);
					TestTrue(Text, FMath::Abs(RightDiff) <= 2.0);
				}
			}
			// The blocks: heading, gems, first slot, grid, slots.
			const TArray<TSharedPtr<FJsonValue>>* RefBlocks = nullptr;
			if (TestTrue(At + TEXT(": the reference has blocks"), Ref->TryGetArrayField(TEXT("blocks"), RefBlocks)) && TestEqual(At + TEXT(": two blocks in the reference"), RefBlocks->Num(), Blocks.Num()))
			{
				for (int32 B = 0; B < Blocks.Num(); ++B)
				{
					const TSharedPtr<FJsonObject> RB = (*RefBlocks)[B]->AsObject();
					const FString Name = RB->GetStringField(TEXT("name"));
					TestEqual(At + TEXT(": block heading"), Page->GetBlockName(Blocks[B]), Name);
					TestEqual(At + TEXT(": slots of ") + Name, Page->NumBlockSlots(Blocks[B]), int32(RB->GetNumberField(TEXT("slots"))));
					Check(Name + TEXT(" heading"), Local(RectOf(Page->GetBlockHeading(Blocks[B]))), RefRects(RB, TEXT("heading"))[0], true);
					Check(Name + TEXT(" first_slot"), Local(RectOf(Page->GetBlockSlot(Blocks[B], 0))), RefRects(RB, TEXT("first_slot"))[0], true);
					Check(Name + TEXT(" grid"), Local(RectOf(Page->GetBlockGrid(Blocks[B]))), RefRects(RB, TEXT("grid"))[0], true);
					const TArray<FRefRect> Gems = RefRects(RB, TEXT("gems"));
					// Automation build 1 (2026-12-05): two gems where the reference has four; they sit in its last two places (Sort in the third).
					const TArray<TSharedPtr<SPersonalUIGem>>& Built = Page->GetBlockHeading(Blocks[B])->GetGems();
					const int32 Gone = Gems.Num() - Built.Num();
					TestEqual(At + TEXT(": two gems fewer than the reference on ") + Name, Gone, 2);
					for (int32 G = 0; G < Built.Num() && Gems.IsValidIndex(G + Gone); ++G)
					{
						Check(FString::Printf(TEXT("%s gems %d"), *Name, G + 1), Local(RectOf(Built[G])), Gems[G + Gone], true);
					}
				}
			}

			// Pixels, leaving out what is an example in the reference or drawn by another font engine: the inside of every slot
			// with an icon (item icons, the empty-place symbols, counts, the reference's outlines and key badges on items), the
			// model's inside, the gems (the reference draws some available; D2 draws every gem not available), every text, and the
			// scrollbar's handle (the reference's handle is a fixed example).
			TArray<FIntRect> Skip;
			auto SkipWidget = [&](const TSharedPtr<SWidget>& W, int32 Grow) { const FIntRect R = Local(RectOf(W)); Skip.Add(FIntRect(R.Min - FIntPoint(Grow, Grow), R.Max + FIntPoint(Grow, Grow))); };
			for (int32 I = 0; I < PersonalUIBackpack::Places().Num(); ++I)
			{
				SkipWidget(Page->GetPlace(I), 1);
			}
			for (int32 I = 0; I < Page->NumPackSlots(); ++I)
			{
				SkipWidget(Page->GetPackSlot(I), 3);
			}
			for (int32 B = 0; B < Blocks.Num(); ++B)
			{
				const FPersonalUIBackpackPack* Pack = S.FindPack(Blocks[B]);
				for (int32 I = 0; I < Pack->Items.Num(); ++I)
				{
					SkipWidget(Page->GetBlockSlot(Blocks[B], I), 2);
				}
				// The heading's name.
				const FIntRect H = Local(RectOf(Page->GetBlockHeading(Blocks[B])));
				Skip.Add(FIntRect(H.Min - FIntPoint(2, 2), FIntPoint(H.Min.X + Css(120.f, Step), H.Max.Y + 2)));
			}
			// Inventory sort (2026-12-05): the reference's first gem of each block heading (Sort by Item Type's old place) is the line now.
			if (RefBlocks)
			{
				for (const TSharedPtr<FJsonValue>& Each : *RefBlocks)
				{
					const TArray<FRefRect> Old = RefRects(Each->AsObject(), TEXT("gems"));
					if (Old.Num() == 4)
					{
						Skip.Add(FIntRect(FMath::FloorToInt(Old[0].X) - 3, FMath::FloorToInt(Old[0].Y) - 3, FMath::CeilToInt(Old[0].X + Old[0].W) + 3, FMath::CeilToInt(Old[0].Y + Old[0].H) + 3));
					}
				}
			}
			const FIntRect Model = Local(RectOf(Page->GetModelBox()));
			Skip.Add(FIntRect(Model.Min + FIntPoint(1, 1), Model.Max - FIntPoint(1, 1)));
			for (const TSharedPtr<SPersonalUIGem>& Gem : Page->GetAllGems())
			{
				SkipWidget(Gem, 3);
			}
			for (int32 I = 0; I < 5; ++I)
			{
				SkipWidget(Page->GetRatingName(I), 2);
				SkipWidget(Page->GetRatingValue(I), 3);
			}
			{
				const FIntRect H = Local(RectOf(Page->GetRatingsHeading()));
				Skip.Add(FIntRect(H.Min - FIntPoint(2, 2), FIntPoint(H.Min.X + Css(100.f, Step), H.Max.Y + 2)));
			}
			SkipWidget(Page->GetTargetText(), 2);
			// The section tabs' labels (their text is drawn by different font engines; as the D1 pictures leave them out).
			if (const TSharedPtr<SPersonalUITabs> Tabs = PersonalUIMenu::FindWidget(Id)->GetSectionTabs())
			{
				const int32 In = Css(4.f, Step);
				for (const TSharedPtr<SPersonalUITab>& Tab : Tabs->GetTabs())
				{
					const FIntRect T = Local(RectOf(Tab));
					Skip.Add(FIntRect(T.Min.X + In - 2, T.Min.Y + In - 2, T.Max.X - In + 2, T.Max.Y + 2));
				}
			}
			// The reference's example places in the packs column past the character's packs (it draws nine), with their meters.
			{
				const TArray<FRefRect> Column = RefRects(Ref, TEXT("packs_column"));
				for (int32 I = Page->NumPackSlots(); I < Column.Num(); ++I)
				{
					const FRefRect& R = Column[I];
					Skip.Add(FIntRect(FMath::FloorToInt(R.X) - 3, FMath::FloorToInt(R.Y) - 3, FMath::CeilToInt(R.X + R.W) + Css(12.f, Step), FMath::CeilToInt(R.Y + R.H) + 3));
				}
			}
			SkipWidget(Page->GetBurdenValue(), 6);
			{
				// The handle: the bar between its arrow blocks.
				const FIntRect Bar = Local(RectOf(Page->GetScrollBox()->GetBar()));
				const int32 Cap = PersonalUISizes::Px(ESize::ScrollArrow, Step);
				Skip.Add(FIntRect(Bar.Min.X, Bar.Min.Y + Cap, Bar.Max.X, Bar.Max.Y - Cap));
			}
			double Sum = 0;
			int64 Count = 0, Over = 0;
			FPicture Diff = Client;
			for (int32 Y = 0; Y < FMath::Min(Client.H, Reference.H); ++Y)
			{
				for (int32 X = 0; X < FMath::Min(Client.W, Reference.W); ++X)
				{
					const FIntPoint P(X, Y);
					const bool bSkip = Skip.ContainsByPredicate([&P](const FIntRect& R) { return R.Contains(P); });
					const FColor A = Client.At(X, Y), B = Reference.At(X, Y);
					const int32 DR = FMath::Abs(A.R - B.R), DG = FMath::Abs(A.G - B.G), DB = FMath::Abs(A.B - B.B);
					const uint8 V = uint8(FMath::Min(255, FMath::Max3(DR, DG, DB) * 4));
					Diff.Pixels[Y * Diff.W + X] = bSkip ? FColor(0, 0, 60) : FColor(V, V, V);
					if (bSkip)
					{
						continue;
					}
					Sum += (DR + DG + DB) / 3.0;
					++Count;
					Over += FMath::Max3(DR, DG, DB) > 24 ? 1 : 0;
				}
			}
			SavePng(Base + TEXT("_diff.png"), Diff);
			const double Mean = Count ? Sum / Count : 0.0, Share = Count ? double(Over) / Count : 0.0;
			Summary.Add(FString::Printf(TEXT("Backpack_Page | %d | %.2f (%s) | %.2f, %.2f%% | %dx%d, %dx%d"), Step, Worst, *WorstPiece, Mean, Share * 100.0, Client.W, Client.H, Reference.W, Reference.H));
			AddInfo(Summary.Last());
			TestTrue(At + TEXT(": the client's size is the reference's"), Client.W == Reference.W && Client.H == Reference.H);
			TestTrue(FString::Printf(TEXT("%s: pixels match the reference (mean %.2f, share > 24 %.2f%%)"), *At, Mean, Share * 100.0), Mean <= 1.5 && Share <= 0.01);
		}

		// Gems: every one with the disabled body, but the toggles that stage D3 made available (Show Protected Items, each block's
		// Protect Pack); with no target, no vendor and no player selected the others are not available.
		for (const TSharedPtr<SPersonalUIGem>& Gem : Page->GetAllGems())
		{
			const FString Name = Page->TipFor(Gem);
			const bool bAvailable = Name == TEXT("Show Protected Items") || Name == TEXT("Pack Window") || Name == TEXT("Sort by: Item Type") || Name == TEXT("Auto Combine") || Name == TEXT("Recharge Equipment") || Name == TEXT("Autopack") || Name == TEXT("Global Inventory");
			TestEqual(At + TEXT(": ") + Name + TEXT(" drawn available or not"), !Gem->GetBodyName().ToString().EndsWith(TEXT("disabled")), bAvailable);
		}

		// The model box: the thin line and its black outside, the dark ground inside.
		{
			const FIntRect Mb = RectOf(Page->GetModelBox());
			// The line is 1 css px; the palette draws this one about a tenth darker than thin-line (its reference reads 129,108,75 at
			// 100%, the name box's line 144,120,84), and the client matches it.
			const int32 L = Css(1.f, Step);
			const FColor Line = Picture.At(Mb.Min.X - 1, Mb.Min.Y + Mb.Height() / 2), Outside = Picture.At(Mb.Min.X - L - 1, Mb.Min.Y + Mb.Height() / 2);
			const FColor Corner = Picture.At(Mb.Min.X + 2, Mb.Min.Y + 2), Lit = Picture.At(Mb.Min.X + Mb.Width() / 2, Mb.Min.Y + Mb.Height() * 2 / 5);
			TestTrue(At + FString::Printf(TEXT(": the model box's line is the reference's (%d,%d,%d; reference 129,108,75 at 100%%)"), Line.R, Line.G, Line.B),
				FMath::Abs(Line.R - 129) <= 4 && FMath::Abs(Line.G - 108) <= 4 && FMath::Abs(Line.B - 75) <= 4);
			TestTrue(At + FString::Printf(TEXT(": black outside it (%d,%d,%d)"), Outside.R, Outside.G, Outside.B), Outside.R <= 12 && Outside.G <= 12 && Outside.B <= 12);
			TestTrue(At + FString::Printf(TEXT(": the inside is dark at the corner (%d) and lit two fifths down (%d)"), Corner.R, Lit.R), Corner.R <= 4 && Lit.R >= 18 && Lit.R <= 34);
		}

		// One-line tooltips over a pack item and a worn item.
		for (const TPair<FString, TSharedPtr<SWidget>>& Tip : {TPair<FString, TSharedPtr<SWidget>>(TEXT("PackItem"), Page->GetBlockSlot(Player, 2)),
			TPair<FString, TSharedPtr<SWidget>>(TEXT("WornItem"), Page->GetPlaceSlot(PersonalUIBackpack::FindPlace(TEXT("Chest"))))})
		{
			TestTrue(At + TEXT(": a tooltip over the ") + Tip.Key, Page->ShowTipFor(Tip.Value));
			const FPicture Shot = Render(Root, Screen);
			const TSharedPtr<SWidget> Popup = Page->GetTipAnchor()->GetPopup();
			const FIntRect Plate = RectOf(Popup);
			const PersonalUIFonts::FSpec Small = PersonalUIFonts::Small();
			const int32 Wanted = PersonalUIFonts::LineHeightPx(Small, Step) + 2 * (Css(2.f, Step) + Css(3.f, Step));
			TestTrue(At + FString::Printf(TEXT(": the %s tooltip is one line (%d px high, wanted %d)"), *Tip.Key, Plate.Height(), Wanted), FMath::Abs(Plate.Height() - Wanted) <= 1);
			const FIntRect Around(Plate.Min - FIntPoint(Css(60.f, Step), Css(60.f, Step)), Plate.Max + FIntPoint(Css(60.f, Step), Css(20.f, Step)));
			SavePng(Out / FString::Printf(TEXT("%d/Backpack_Tip_%s.png"), Step, *Tip.Key), Crop(Shot, Around));
			Page->CloseTip();
		}

		// Text centering: the name box's capitals on the middle of its inside, within 0.6 px (stage B's measure).
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			SPersonalUIBackpackPage::SetTargetTextForTests(TEXT("HHHH"));
			const FString Id2 = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
			D.MoveTo(Id2, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
			Render(Root, Screen);
			const FPicture Shot = Render(Root, Screen);
			const TSharedRef<SPersonalUIBackpackPage> P2 = PersonalUIBackpack::Pages().Last();
			const FIntRect Box = RectOf(P2->GetTargetBox());
			const FCaps Caps = MeasureCaps(Shot, FIntRect(Box.Min.X + 2, Box.Min.Y, Box.Max.X - 2, Box.Max.Y));
			const double Middle = Box.Min.Y + Box.Height() / 2.0;
			TestTrue(At + TEXT(": the name box's capitals found"), Caps.bFound);
			TestTrue(At + FString::Printf(TEXT(": the name box's capitals centered (cap middle %.2f, box middle %.2f, off %+.2f px)"), Caps.Middle(), Middle, Caps.Middle() - Middle),
				Caps.bFound && FMath::Abs(Caps.Middle() - Middle) <= 0.6);
			AddInfo(FString::Printf(TEXT("%s: name box capitals off %+.2f px"), *At, Caps.Middle() - Middle));
			SPersonalUIBackpackPage::SetTargetTextForTests(FString());
		}

		// No pack open: an empty list. Every pack open: the list scrolls and its scrollbar sits inside the box at the right.
		for (const bool bAll : {false, true})
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIBackpack::FOpenPacks& Open = PersonalUIBackpack::OpenPacks();
			for (const FPersonalUIBackpackPack& Pack : S.Packs)
			{
				Open.SetOpen(Pack, bAll);
			}
			const FString Id3 = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
			D.MoveTo(Id3, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
			Render(Root, Screen);
			const FPicture Shot = Render(Root, Screen);
			const TSharedRef<SPersonalUIBackpackPage> P3 = PersonalUIBackpack::Pages().Last();
			const FString Name = bAll ? TEXT("Backpack_AllPacks") : TEXT("Backpack_NoPack");
			const FIntRect W3 = D.Rect(Id3);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, *Name), Crop(Shot, FIntRect(W3.Min - FIntPoint(M, M), W3.Max + FIntPoint(M, M))));
			const FIntRect List = RectOf(P3->GetScrollBox());
			if (bAll)
			{
				TestEqual(At + TEXT(": every pack open: six blocks"), P3->GetBlocks().Num(), 6);
				TestTrue(At + TEXT(": every pack open: the list scrolls"), P3->GetScrollBox()->IsNeeded());
				const FIntRect Bar = RectOf(P3->GetScrollBox()->GetBar());
				TestTrue(At + FString::Printf(TEXT(": the scrollbar inside the box at the right (bar %d..%d, list %d..%d)"), Bar.Min.X, Bar.Max.X, List.Min.X, List.Max.X),
					Bar.Max.X == List.Max.X && Bar.Width() == PersonalUISizes::Px(ESize::ScrollbarWidth, Step) && Bar.Min.Y == List.Min.Y && Bar.Max.Y == List.Max.Y);
			}
			else
			{
				TestEqual(At + TEXT(": no pack open: no block"), P3->GetBlocks().Num(), 0);
				TestFalse(At + TEXT(": no pack open: nothing to scroll"), P3->GetScrollBox()->IsNeeded());
				// The list's inside is its plain ground: no slot, no heading (the middle row, left to right, varies by less than 12 levels).
				int32 Lo = 255, Hi = 0;
				const int32 Y = List.Min.Y + List.Height() / 2;
				for (int32 X = List.Min.X + Css(20.f, Step); X < List.Max.X - Css(40.f, Step); ++X)
				{
					Lo = FMath::Min(Lo, int32(Shot.At(X, Y).G));
					Hi = FMath::Max(Hi, int32(Shot.At(X, Y).G));
				}
				TestTrue(At + FString::Printf(TEXT(": no pack open: the list is empty (levels %d to %d)"), Lo, Hi), Hi - Lo < 12);
			}
		}
		PersonalUIMenu::CloseAll(TEXT("test"));
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}
// ---------------------------------------------------------------------------------------------------------------------------
// Changes from gvbz's check (stage D2, 2026-11-26)

namespace PersonalUIBackpackTests
{
	/** The Backpack page inside a widget (a window's page box), or null. */
	TSharedPtr<SPersonalUIBackpackPage> FindPageIn(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget)
		{
			return nullptr;
		}
		if (Widget->GetType() == FName(TEXT("SPersonalUIBackpackPage")))
		{
			return StaticCastSharedPtr<SPersonalUIBackpackPage>(Widget);
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			if (const TSharedPtr<SPersonalUIBackpackPage> Found = FindPageIn(Children->GetChildAt(I)))
			{
				return Found;
			}
		}
		return nullptr;
	}

	/** Another character, for a new login: other items, another worn item, other packs. */
	FPersonalUIBackpackSnapshot MakeSecondCharacter()
	{
		FPersonalUIBackpackSnapshot S = MakeInventory(2);
		S.Character = TEXT("Second");
		S.Packs[0].Items.SetNum(7);
		S.Worn = TArray<FPersonalUIBackpackItem>();
		S.Worn.SetNum(PersonalUIBackpack::Places().Num());
		S.Worn[PersonalUIBackpack::FindPlace(TEXT("Head"))] = Item(0x80004001, TEXT("Leather Cap"));
		S.Burden = 5000;
		S.ModelHash = 3;
		return S;
	}
}

// Point 1: the page is filled on its first open by every route, and when it opens before the server has sent the inventory.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackFirstOpenTest, "ACE.Personal.UI.Backpack.FirstOpen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackFirstOpenTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("FirstOpen.json"));
	PersonalUIScale::SetTestStep(100);
	PersonalUIMenu::SetShiftForTests(TOptional<bool>());
	ON_SCOPE_EXIT { PersonalUIMenu::SetShiftForTests(TOptional<bool>()); };
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 1000);
	D.SetScreen(Screen, 100);
	FHitScene Scene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
	const int32 Backpack = PersonalUIMenu::FindSection(TEXT("Backpack"));
	const int32 Community = PersonalUIMenu::FindSection(TEXT("Community"));

	// The client as the page reads it: a character in the world with the made-up inventory, or none yet.
	bool bInWorld = true;
	FPersonalUIBackpackSnapshot Live = MakeInventory();
	Live.PackPlaces = 7;
	auto UseLive = [&bInWorld, &Live]
	{
		PersonalUIBackpack::SetLiveSourceForTests([&bInWorld, &Live](FPersonalUIBackpackSnapshot& Out)
		{
			if (!bInWorld)
			{
				return false;
			}
			Out = Live;
			return true;
		});
	};

	// What the window shows on the frame it is painted, with no inventory read in between (no tick).
	auto PageOf = [&](const FString& Id) -> TSharedPtr<SPersonalUIBackpackPage>
	{
		Scene.Paint();
		const TSharedPtr<SPersonalUIMenuWindow> Window = PersonalUIMenu::FindWidget(Id);
		return Window ? FindPageIn(Window->GetPage()) : nullptr;
	};
	auto Filled = [&](const FString& Route, const FString& Id, const FPersonalUIBackpackSnapshot& Want, int32 Step)
	{
		const TSharedPtr<SPersonalUIBackpackPage> Page = PageOf(Id);
		if (!TestTrue(Route + TEXT(": the window has a Backpack page in it"), Page.IsValid()))
		{
			return TSharedPtr<SPersonalUIBackpackPage>();
		}
		TestTrue(Route + TEXT(": it is a live page (fed by the inventory)"), PersonalUIBackpack::Pages().Contains(Page.ToSharedRef()));
		TestEqual(Route + TEXT(": laid out in the window at the page's size"), RectOf(Page).Width(), Css(SPersonalUIBackpackPage::WidthCss, Step));
		TestEqual(Route + TEXT(": the character"), Page->GetShown().Character, Want.Character);
		TestEqual(Route + TEXT(": the blocks (the main backpack)"), Ids(Page->GetBlocks()), Ids({Want.Packs[0].Guid}));
		TestEqual(Route + TEXT(": the main backpack's slots"), Page->NumBlockSlots(Want.Packs[0].Guid), Want.Packs[0].Slots);
		TestEqual(Route + TEXT(": its first item"), Page->TipFor(Page->GetBlockSlot(Want.Packs[0].Guid, 0)), Want.Packs[0].Items[0].Tip);
		int32 Worn = 0, Shown = 0;
		for (int32 P = 0; P < PersonalUIBackpack::Places().Num(); ++P)
		{
			Worn += Want.Worn[P].Guid != 0 ? 1 : 0;
			Shown += Want.Worn[P].Guid != 0 && Page->TipFor(Page->GetPlaceSlot(P)) == Want.Worn[P].Tip ? 1 : 0;
		}
		TestEqual(Route + TEXT(": the worn items"), Shown, Worn);
		TestEqual(Route + TEXT(": the column's packs"), Page->NumPackSlots(), Want.Packs.Num());
		TestEqual(Route + TEXT(": burden"), Page->GetBurdenText(), PersonalUIBackpack::BurdenText(PersonalUIBackpack::BurdenRatio(Want.Burden, Want.Capacity)));
		return Page;
	};
	auto Reset = [&]
	{
		PersonalUIMenu::CloseAll(TEXT("test"));
		UseLive();
		Scene.Paint();
	};

	// The command (the command file sends it right after entering the world).
	Reset();
	{
		// A console command with a world (the console runs those only with one), the new interface on as in the world.
		const bool bWasActive = FPersonalNewInterface::IsActive();
		FPersonalNewInterface::SetActive(true);
		ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
		UWorld* World = GEngine && GEngine->GetWorldContexts().Num() ? GEngine->GetWorldContexts()[0].World() : nullptr;
		TestTrue(TEXT("the command ran"), IConsoleManager::Get().ProcessUserConsoleInput(TEXT("personal.UI.Menu Backpack"), *GLog, World));
	}
	Filled(TEXT("the command"), PersonalUIMenu::FrontWindow(), Live, 100);

	// The section key.
	Reset();
	PersonalUIMenu::SectionKey(Backpack, INDEX_NONE, TEXT("key"));
	Filled(TEXT("the section key"), PersonalUIMenu::FrontWindow(), Live, 100);

	// A click on the Backpack tab of a window on another section.
	Reset();
	{
		const FString Id = PersonalUIMenu::OpenNew(Community, INDEX_NONE, FString(), TEXT("test"));
		Scene.Paint();
		PersonalUIMenu::OnSectionTab(Id, Backpack, false);
		Filled(TEXT("a click on the tab"), Id, Live, 100);
	}

	// Shift and click on the Backpack tab: another window.
	Reset();
	{
		const FString Id = PersonalUIMenu::OpenNew(Community, INDEX_NONE, FString(), TEXT("test"));
		Scene.Paint();
		PersonalUIMenu::SetShiftForTests(true);
		PersonalUIMenu::OnSectionTab(Id, Backpack, true);
		PersonalUIMenu::SetShiftForTests(TOptional<bool>());
		const FString New = PersonalUIMenu::FindShowing(Backpack, INDEX_NONE);
		TestNotEqual(TEXT("Shift and click: another window"), New, Id);
		Filled(TEXT("Shift and click"), New, Live, 100);
	}

	// gvbz's check: the window opened and the Interface Scale changed in the same frame (the command file set 120%). The window
	// is built again at the new scale; the page must be in it, at the new scale, filled.
	Reset();
	{
		PersonalUIMenu::SectionKey(Backpack, INDEX_NONE, TEXT("key"));
		const FString Id = PersonalUIMenu::FrontWindow();
		PersonalUIScale::SetTestStep(120);
		D.SetScreen(Screen, 120);
		Filled(TEXT("opened, then the scale changed"), Id, Live, 120);
		PersonalUIBackpack::Tick(0.f);
		Filled(TEXT("opened, then the scale changed, a tick later"), Id, Live, 120);
		PersonalUIScale::SetTestStep(100);
		D.SetScreen(Screen, 100);
		Filled(TEXT("the scale changed back"), Id, Live, 100);
	}

	// Opened before the server has sent the inventory: empty, then filled as soon as it arrives, with no section change.
	Reset();
	{
		bInWorld = false;
		UseLive();
		PersonalUIMenu::SectionKey(Backpack, INDEX_NONE, TEXT("key"));
		const FString Id = PersonalUIMenu::FrontWindow();
		const TSharedPtr<SPersonalUIBackpackPage> Before = PageOf(Id);
		if (TestTrue(TEXT("before the inventory: a page"), Before.IsValid()))
		{
			TestFalse(TEXT("before the inventory: nothing to show"), Before->GetShown().bValid);
			TestEqual(TEXT("before the inventory: no block"), Before->GetBlocks().Num(), 0);
			TestEqual(TEXT("before the inventory: an empty column"), Before->NumColumnPlaces(), 0);
		}
		bInWorld = true;
		FPlatformProcess::Sleep(0.25f);
		PersonalUIBackpack::Tick(0.f);
		const TSharedPtr<SPersonalUIBackpackPage> After = Filled(TEXT("the inventory arrived"), Id, Live, 100);
		TestTrue(TEXT("the inventory arrived: the same page, no section change"), After == Before);
	}

	// A new login: the window is closed when leaving the world (D1: none is open after a login); another character enters the
	// world and opens Backpack: the page shows that character from its first frame, not the one before.
	Reset();
	{
		PersonalUIMenu::SectionKey(Backpack, INDEX_NONE, TEXT("key"));
		Filled(TEXT("the first character"), PersonalUIMenu::FrontWindow(), Live, 100);
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIBackpack::Tick(0.f);
		Live = MakeSecondCharacter();
		PersonalUIMenu::SectionKey(Backpack, INDEX_NONE, TEXT("key"));
		Filled(TEXT("after a new login, another character"), PersonalUIMenu::FrontWindow(), Live, 100);
	}
	return true;
}

// Points 3 and 4: the packs column has retail's places (empty ones with retail's symbol) and retail's tooltips.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackColumnTest, "ACE.Personal.UI.Backpack.Column",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackColumnTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using PersonalUIBackpack::PackPlacesFor;
	// Retail's number of side pack places (ACEUIGameplayBinder::RefreshInventoryOverlays).
	TestEqual(TEXT("no capacity sent, no pack: 7"), PackPlacesFor(0, 0), 7);
	TestEqual(TEXT("no capacity sent, 3 packs: 7"), PackPlacesFor(0, 3), 7);
	TestEqual(TEXT("capacity 8 sent (an augmentation): 8"), PackPlacesFor(8, 3), 8);
	TestEqual(TEXT("capacity 2 sent, 3 packs: never fewer than the packs"), PackPlacesFor(2, 3), 3);
	TestEqual(TEXT("capacity 30 sent: 24 at most"), PackPlacesFor(30, 0), 24);

	FFixture Fixture(TEXT("Column.json"));
	PersonalUIScale::SetTestStep(100);
	static const FSlateColorBrush EmptyBrush(FLinearColor(FColor(0x40, 0x40, 0x48)));
	FPersonalUIBackpackArt Art = FlatArt();
	Art.EmptyPack = [] { return &EmptyBrush; };
	PersonalUIBackpack::SetArtForTests(&Art);
	FPersonalUIBackpackSnapshot S = MakeInventory(3);
	S.PackPlaces = PackPlacesFor(0, 3);
	PersonalUIBackpack::SetSnapshotForTests(&S);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 1000);
	D.SetScreen(Screen, 100);
	FHitScene Scene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
	const FString Id = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
	D.MoveTo(Id, FIntPoint(100, 50));
	Scene.Paint();
	const TSharedRef<SPersonalUIBackpackPage> Page = PersonalUIBackpack::Pages().Last();

	// 0, 3 and 7 side packs with no capacity sent: the main backpack and 7 places; then a capacity the server sends.
	for (const int32 Packs : {0, 3, 7})
	{
		FPersonalUIBackpackSnapshot Next = MakeInventory(Packs);
		Next.PackPlaces = PackPlacesFor(0, Packs);
		PersonalUIBackpack::SetSnapshotForTests(&Next);
		Scene.Paint();
		TestEqual(FString::Printf(TEXT("%d side packs: 8 places"), Packs), Page->NumColumnPlaces(), 8);
		TestEqual(FString::Printf(TEXT("%d side packs: the packs' places"), Packs), Page->NumPackSlots(), 1 + Packs);
		const int32 Step = Css(46.f, 100);
		bool bInOrder = true;
		for (int32 I = 1; I < Page->NumColumnPlaces(); ++I)
		{
			bInOrder &= RectOf(Page->GetColumnPlace(I)).Min.Y - RectOf(Page->GetColumnPlace(I - 1)).Min.Y == Step;
		}
		TestTrue(FString::Printf(TEXT("%d side packs: the places one under another, 46 css px apart"), Packs), bInOrder);
	}
	for (const TPair<int32, int32>& Case : {TPair<int32, int32>(8, 9), TPair<int32, int32>(12, 13), TPair<int32, int32>(24, SPersonalUIBackpackPage::MaxColumnPlaces())})
	{
		FPersonalUIBackpackSnapshot Next = MakeInventory(3);
		Next.PackPlaces = PackPlacesFor(Case.Key, 3);
		PersonalUIBackpack::SetSnapshotForTests(&Next);
		TestEqual(FString::Printf(TEXT("capacity %d sent: places"), Case.Key), Page->NumColumnPlaces(), Case.Value);
	}
	TestEqual(TEXT("the page has room for 13 places"), SPersonalUIBackpackPage::MaxColumnPlaces(), 13);

	// Back to 3 side packs and 7 places.
	PersonalUIBackpack::SetSnapshotForTests(&S);
	Scene.Paint();
	// Retail's tooltips (ACEUIGameplayBinder.cpp, the packs column).
	TestEqual(TEXT("the main backpack's tooltip"), Page->TipFor(Page->GetPackSlot(0)), FString(TEXT("Main Pack")));
	TestEqual(TEXT("a side pack's tooltip"), Page->TipFor(Page->GetPackSlot(1)), FString(TEXT("Pack (5/24 items)")));
	TestEqual(TEXT("another side pack's tooltip"), Page->TipFor(Page->GetPackSlot(2)), FString(TEXT("Pack 2 (5/24 items)")));
	TestTrue(TEXT("the tooltip opens in the one-line tooltip"), Page->ShowTipFor(Page->GetPackSlot(1)) && Page->GetOpenTipText() == TEXT("Pack (5/24 items)"));
	Page->CloseTip();
	// An empty place: retail's empty pack symbol, no tooltip, nothing on a press.
	const TSharedPtr<SPersonalUIItemSlot> Empty = Page->GetColumnPlace(4);
	if (TestTrue(TEXT("an empty place"), Empty.IsValid()))
	{
		TestEqual(TEXT("an empty place: no tooltip"), Page->TipFor(Empty), FString());
		TestFalse(TEXT("an empty place: no tooltip opens"), Page->ShowTipFor(Empty));
		TestFalse(TEXT("an empty place: not outlined"), Empty->GetPieceName().ToString().Contains(TEXT("selected")));
		const TArray<int32> Blocks = Page->GetBlocks();
		const SPersonalUIBackpackPage::FStats Before = Page->GetStats();
		Scene.Paint();
		const FIntPoint At = RectOf(Empty).Min + FIntPoint(10, 10);
		TestTrue(TEXT("an empty place: over the window's piece (no world click)"), Scene.IsOverPiece(At));
		for (const FKey& Button : {EKeys::LeftMouseButton, EKeys::RightMouseButton})
		{
			Scene.Click(At, Button);
		}
		TestEqual(TEXT("an empty place: a press opens nothing"), Ids(Page->GetBlocks()), Ids(Blocks));
		TestEqual(TEXT("an empty place: nothing built again"), Page->GetStats().Column + Page->GetStats().Slots, Before.Column + Before.Slots);
	}
	// A pack's tooltip follows its items.
	{
		FPersonalUIBackpackSnapshot Next = S;
		Next.Packs[1].Items.Add(Item(0x80009002, TEXT("Picked Up")));
		PersonalUIBackpack::SetSnapshotForTests(&Next);
		TestEqual(TEXT("an item put in the pack: its tooltip"), Page->TipFor(Page->GetPackSlot(1)), FString(TEXT("Pack (6/24 items)")));
	}
	// A pack still opens from its place.
	{
		PersonalUIBackpack::SetSnapshotForTests(&S);
		Scene.Paint();
		Scene.Click(RectOf(Page->GetPackSlot(2)).Min + FIntPoint(10, 10));
		TestEqual(TEXT("a pack's place still opens its block"), Ids(Page->GetBlocks()), Ids({Player, S.Packs[2].Guid}));
	}
	return true;
}

// Point 5: the sigil places are hidden until their Aetheria is unlocked, as retail, and follow it live.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackSigilsTest, "ACE.Personal.UI.Backpack.Sigils",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackSigilsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	const int32 Sigils[3] = {FindPlace(TEXT("Sigil1")), FindPlace(TEXT("Sigil2")), FindPlace(TEXT("Sigil3"))};
	// Retail's condition: the place's bit (1, 2, 4) in the player's AetheriaUnlocked.
	for (int32 K = 0; K < 3; ++K)
	{
		TestEqual(FString::Printf(TEXT("Sigil%d: its bit"), K + 1), SigilBit(Sigils[K]), 1 << K);
	}
	TestEqual(TEXT("another place: no bit"), SigilBit(FindPlace(TEXT("Head"))), 0);
	for (int32 Bits = 0; Bits < 8; ++Bits)
	{
		for (int32 K = 0; K < 3; ++K)
		{
			TestEqual(FString::Printf(TEXT("unlocked %d: Sigil%d shown"), Bits, K + 1), IsPlaceShown(Sigils[K], Bits), (Bits & (1 << K)) != 0);
		}
		TestTrue(FString::Printf(TEXT("unlocked %d: the head place shown"), Bits), IsPlaceShown(FindPlace(TEXT("Head")), Bits));
	}

	FFixture Fixture(TEXT("Sigils.json"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIBackpackSnapshot S = MakeInventory();
	S.SigilsUnlocked = 0;
	S.Worn[Sigils[0]] = Item(0x80003010, TEXT("Blue Aetheria"));
	PersonalUIBackpack::SetSnapshotForTests(&S);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 1000);
	D.SetScreen(Screen, 100);
	FHitScene Scene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
	PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
	Scene.Paint();
	const TSharedRef<SPersonalUIBackpackPage> Page = PersonalUIBackpack::Pages().Last();
	auto ShownPlaces = [&]
	{
		Scene.Paint();
		FString Out;
		for (int32 K = 0; K < 3; ++K)
		{
			const bool bShown = Page->IsPlaceShown(Sigils[K]) && Page->GetPlace(Sigils[K])->GetVisibility().IsVisible();
			Out += bShown ? TEXT("1") : TEXT("0");
		}
		return Out;
	};
	TestEqual(TEXT("none unlocked: the three sigil places hidden"), ShownPlaces(), FString(TEXT("000")));
	TestTrue(TEXT("none unlocked: the other places shown"), Page->GetPlace(FindPlace(TEXT("Head")))->GetVisibility().IsVisible());
	for (const TPair<int32, const TCHAR*>& Case : {TPair<int32, const TCHAR*>(1, TEXT("100")), TPair<int32, const TCHAR*>(3, TEXT("110")),
		TPair<int32, const TCHAR*>(7, TEXT("111")), TPair<int32, const TCHAR*>(4, TEXT("001")), TPair<int32, const TCHAR*>(0, TEXT("000"))})
	{
		const SPersonalUIBackpackPage::FStats Was = Page->GetStats();
		const int32 Changed = FMath::CountBits64(uint64(Case.Key ^ S.SigilsUnlocked));
		S.SigilsUnlocked = Case.Key;
		PersonalUIBackpack::SetSnapshotForTests(&S);
		TestEqual(FString::Printf(TEXT("unlocked %d: the sigil places shown"), Case.Key), ShownPlaces(), FString(Case.Value));
		TestEqual(FString::Printf(TEXT("unlocked %d: only the places that changed built again"), Case.Key), Page->GetStats().Worn - Was.Worn, Changed);
	}
	S.SigilsUnlocked = 1;
	PersonalUIBackpack::SetSnapshotForTests(&S);
	TestEqual(TEXT("unlocked: the worn sigil's tooltip"), Page->TipFor(Page->GetPlaceSlot(Sigils[0])), FString(TEXT("Blue Aetheria")));
	return true;
}

// Point 2: the model fills the model box from head to feet with an even margin, centered, for every heritage and size.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackModelFitTest, "ACE.Personal.UI.Backpack.ModelFit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackModelFitTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpackRig;
	const float Aspect = float(TargetW) / float(TargetH);
	const float Margin = MarginCss / BoxHeightCss;
	const double TanV = FMath::Tan(FMath::DegreesToRadians(double(VerticalFovDegrees) * 0.5));
	// Where a point lands in the picture (pixels from its top left) seen from a fit's camera.
	auto Project = [&](const FVector& Camera, const FVector& P)
	{
		const double D = P.Y - Camera.Y;
		const double U = (P.X - Camera.X) / (D * TanV * Aspect), V = (P.Z - Camera.Z) / (D * TanV);
		return FVector2D((1.0 + U) * 0.5 * TargetW, (1.0 - V) * 0.5 * TargetH);
	};
	// The fit on made-up figures: a tall one, a small one, one off center and deep, a wide one.
	{
		struct FCase
		{
			const TCHAR* Name;
			FBox Box;
		};
		for (const FCase& C : {FCase{TEXT("a standing figure"), FBox(FVector(-30, -20, 0), FVector(30, 20, 180))},
			FCase{TEXT("a small figure"), FBox(FVector(-8, -5, 0), FVector(8, 5, 40))},
			FCase{TEXT("a deep figure off center"), FBox(FVector(500, 300, 1000), FVector(560, 700, 1150))},
			FCase{TEXT("a wide figure"), FBox(FVector(-200, -50, 0), FVector(200, 50, 120))}})
		{
			TArray<FVector> Points;
			for (int32 K = 0; K < 8; ++K)
			{
				Points.Add(FVector((K & 1) ? C.Box.Max.X : C.Box.Min.X, (K & 2) ? C.Box.Max.Y : C.Box.Min.Y, (K & 4) ? C.Box.Max.Z : C.Box.Min.Z));
			}
			const FFit Fit = FitCamera(Points, Aspect, Margin);
			FBox2D Seen(ForceInit);
			for (const FVector& P : Points)
			{
				Seen += Project(Fit.Camera, P);
			}
			const double Top = Seen.Min.Y / 2.0, Bottom = (TargetH - Seen.Max.Y) / 2.0, Left = Seen.Min.X / 2.0, Right = (TargetW - Seen.Max.X) / 2.0;
			AddInfo(FString::Printf(TEXT("%s: top %.2f, bottom %.2f, left %.2f, right %.2f css px%s"), C.Name, Top, Bottom, Left, Right, Fit.bWidthLimited ? TEXT(" (width)") : TEXT("")));
			TestTrue(FString::Printf(TEXT("%s: a fit"), C.Name), Fit.bValid);
			TestTrue(FString::Printf(TEXT("%s: centered across"), C.Name), FMath::Abs(Left - Right) < 0.1);
			TestTrue(FString::Printf(TEXT("%s: centered up and down"), C.Name), FMath::Abs(Top - Bottom) < 0.1);
			if (Fit.bWidthLimited)
			{
				TestTrue(FString::Printf(TEXT("%s: as wide as the box less the margin"), C.Name), FMath::Abs(Left - MarginCss) < 0.1);
			}
			else
			{
				TestTrue(FString::Printf(TEXT("%s: as high as the box less the margin"), C.Name), FMath::Abs(Top - MarginCss) < 0.1);
			}
		}
	}

	// The real characters from the retail DAT files, drawn by the rig: one per heritage (from character creation) and a human
	// at two other sizes.
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No rendering here: the drawn characters are checked in the -RenderOffscreen group."));
		return true;
	}
	UWorld::InitializationValues Values;
	Values.AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	World->SetGameInstance(GI);
	GI->Init();
	FRig Rig;
	ON_SCOPE_EXIT
	{
		Rig.Release();
		GI->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	UACEDatSubsystem* Dat = GI->GetSubsystem<UACEDatSubsystem>();
	if (!Dat || !Dat->LoadDatDirectory(ACETestDatDirectory()))
	{
		AddInfo(TEXT("No retail DAT files on this computer: the drawn characters are skipped."));
		return true;
	}
	UACEUIResourceResolver* R = NewObject<UACEUIResourceResolver>();
	R->Initialize(Dat);
	FACECharacterCreation Creation;
	FString Error;
	if (!Creation.Load(*Dat->GetPortalDat(), Error))
	{
		AddError(TEXT("character creation not read from the DAT files: ") + Error);
		return false;
	}
	struct FFigure
	{
		uint32 Heritage;
		float Scale;
	};
	TArray<FFigure> Figures;
	TArray<uint32> Heritages;
	Creation.Heritages.GetKeys(Heritages);
	Heritages.Sort();
	for (const uint32 H : Heritages)
	{
		Figures.Add({H, 0.f});
	}
	Figures.Add({1u, 0.8f});
	Figures.Add({1u, 1.25f});
	// The first one again: the rig reuses its parts; a part hidden for an earlier character must not stay hidden.
	Figures.Add({Heritages.Num() ? Heritages[0] : 1u, -1.f});
	TMap<FString, FIntRect> Drawn;
	TestTrue(TEXT("the rig"), Rig.Ensure(World));
	const FString Out = PictureDir() / TEXT("Backpack/Model");
	TArray<FString> Lines;
	for (const FFigure& F : Figures)
	{
		Creation.SelectHeritage(F.Heritage);
		TArray<uint32> Sexes;
		Creation.Heritage()->Sexes.GetKeys(Sexes);
		Sexes.Sort();
		Creation.SelectSex(Sexes.Num() ? Sexes[0] : 1);
		FACEWorldObject Object;
		if (!TestTrue(FString::Printf(TEXT("heritage %u: its appearance"), F.Heritage), Creation.BuildAppearance(Object)))
		{
			continue;
		}
		if (F.Scale > 0.f)
		{
			Object.Scale = F.Scale;
		}
		const FString Name = FString::Printf(TEXT("heritage %u%s"), F.Heritage, F.Scale > 0.f ? *FString::Printf(TEXT(" at size %.2f"), F.Scale) : F.Scale < 0.f ? TEXT(", again") : TEXT(""));
		if (!TestTrue(Name + TEXT(": put on the rig"), Rig.Apply(Object, R->ResolvePaperDollAnimation(int32(F.Heritage)))))
		{
			continue;
		}
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			World->Tick(LEVELTICK_All, 1.f / 30.f);
			Rig.CaptureAgain();
			FlushRenderingCommands();
		}
		TArray<FLinearColor> Pixels;
		Rig.GetTarget()->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Pixels);
		if (!TestEqual(Name + TEXT(": the picture's size"), Pixels.Num(), TargetW * TargetH))
		{
			continue;
		}
		// The figure: the pixels the capture covers (it stores the opacity inverted: 0 where the character is).
		FIntRect Figure(MAX_int32, MAX_int32, MIN_int32, MIN_int32);
		FPicture Shot;
		Shot.W = TargetW;
		Shot.H = TargetH;
		Shot.Pixels.SetNumUninitialized(Pixels.Num());
		const FLinearColor Ground(FColor(0x1F, 0x1F, 0x22));
		int32 Covered = 0;
		for (int32 Y = 0; Y < TargetH; ++Y)
		{
			for (int32 X = 0; X < TargetW; ++X)
			{
				const FLinearColor& C = Pixels[Y * TargetW + X];
				const float Cover = FMath::Clamp(1.f - C.A, 0.f, 1.f);
				if (Cover > 0.5f)
				{
					Figure.Min = Figure.Min.ComponentMin(FIntPoint(X, Y));
					Figure.Max = Figure.Max.ComponentMax(FIntPoint(X + 1, Y + 1));
					++Covered;
				}
				// As the page draws it: premultiplied over the box's dark ground.
				Shot.Pixels[Y * TargetW + X] = FLinearColor(C.R + Ground.R * (1.f - Cover), C.G + Ground.G * (1.f - Cover), C.B + Ground.B * (1.f - Cover), 1.f).ToFColor(true);
			}
		}
		SavePng(Out / FString::Printf(TEXT("Heritage%u%s.png"), F.Heritage, F.Scale > 0.f ? *FString::Printf(TEXT("_size%d"), FMath::RoundToInt(F.Scale * 100.f)) : F.Scale < 0.f ? TEXT("_again") : TEXT("")), Shot);
		if (!TestTrue(Name + TEXT(": the character is drawn"), Covered > 500))
		{
			continue;
		}
		// In css px (the picture is twice the box).
		const double Top = Figure.Min.Y / 2.0, Bottom = (TargetH - Figure.Max.Y) / 2.0, Left = Figure.Min.X / 2.0, Right = (TargetW - Figure.Max.X) / 2.0;
		const FFit& Fit = Rig.GetFit();
		const FString Line = FString::Printf(TEXT("%s: figure %dx%d px; margins top %.1f, bottom %.1f, left %.1f, right %.1f css px; off center %.1f across, %.1f up and down%s"),
			*Name, Figure.Width(), Figure.Height(), Top, Bottom, Left, Right, (Left - Right) / 2.0, (Top - Bottom) / 2.0, Fit.bWidthLimited ? TEXT("; limited by its width") : TEXT(""));
		AddInfo(Line);
		Lines.Add(Line);
		// Another size of the same character, or the same character again: the same figure in the box (the fit undoes the size).
		const FString Key = FString::FromInt(int32(F.Heritage));
		if (F.Scale == 0.f)
		{
			Drawn.Add(Key, Figure);
		}
		else if (const FIntRect* First = Drawn.Find(Key))
		{
			const bool bSame = FMath::Abs(First->Min.X - Figure.Min.X) <= 4 && FMath::Abs(First->Min.Y - Figure.Min.Y) <= 4
				&& FMath::Abs(First->Max.X - Figure.Max.X) <= 4 && FMath::Abs(First->Max.Y - Figure.Max.Y) <= 4;
			TestTrue(Name + FString::Printf(TEXT(": the same figure as at its own size, within 2 css px (%dx%d against %dx%d px)"), Figure.Width(), Figure.Height(), First->Width(), First->Height()), bSame);
		}
		TestTrue(Name + TEXT(": centered across within 2 css px"), FMath::Abs(Left - Right) / 2.0 <= 2.0);
		TestTrue(Name + TEXT(": centered up and down within 2 css px"), FMath::Abs(Top - Bottom) / 2.0 <= 2.0);
		if (Fit.bWidthLimited)
		{
			TestTrue(Name + TEXT(": as wide as the box less the margin (within 2 css px)"), FMath::Abs(Left - MarginCss) <= 2.0 && FMath::Abs(Right - MarginCss) <= 2.0);
		}
		else
		{
			TestTrue(Name + TEXT(": head to feet: the box's height less the margin (within 2 css px)"), FMath::Abs(Top - MarginCss) <= 2.0 && FMath::Abs(Bottom - MarginCss) <= 2.0);
		}
	}
	FFileHelper::SaveStringArrayToFile(Lines, *(Out / TEXT("Summary.txt")));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Stage D3: the Backpack actions

namespace PersonalUIBackpackTests
{
	using namespace PersonalUIBackpack;

	constexpr int32 OtherPlayer = 0x50000099;
	constexpr int32 Npc = 0x70000042;

	/** The made-up inventory with kinds: the healing potion stacks one kind, items 4, 6 and 8 and the gems of packs 3 to 6 another (a kind in closed packs). */
	FPersonalUIBackpackSnapshot MakeActionInventory()
	{
		FPersonalUIBackpackSnapshot S = MakeInventory();
		for (FPersonalUIBackpackPack& Pack : S.Packs)
		{
			for (int32 I = 0; I < Pack.Items.Num(); ++I)
			{
				FPersonalUIBackpackItem& It = Pack.Items[I];
				if (It.Count > 1 && Pack.bMain)
				{
					It.WeenieClass = 377;
					It.MaxStack = 100;
				}
				else if (Pack.Name == TEXT("Pack"))
				{
					It.WeenieClass = 273;
					It.MaxStack = 25000;
				}
				else if (It.Tip == TEXT("Gem") || (Pack.bMain && (I == 4 || I == 6 || I == 8)))
				{
					It.WeenieClass = 2400;
					It.Tip = TEXT("Gem");
				}
				else
				{
					It.WeenieClass = 1000 + I;
				}
			}
		}
		return S;
	}

	/** A made-up server: answers each step after a few polls, refuses some items, never answers others, and keeps the inventory. */
	struct FFakeServer
	{
		FPersonalUIBackpackSnapshot S;
		TArray<FStep> Sent;
		TArray<FString> ChatLines;
		TArray<int32> Selected;
		TArray<int32> Used;
		TArray<int32> Examined;
		TArray<FPersonalUIConfirmForm> Asked;
		TFunction<void(const FString&)> Answer;
		TSet<int32> Refuse;
		TSet<int32> Silent;
		TSet<int32> CannotGo;
		int32 PollsToAnswer = 2;
		int32 PollsLeft = 0;
		double Clock = 100.0;
		bool bBusyCursor = false;
		int32 BusyCursorChanges = 0;
		int32 WorldPlayer = 0;
		bool bVendor = false;
		/** Pieces of the screen: another window, a creature in the world, an object in the world; elsewhere the ground. */
		FIntRect OtherWindow = FIntRect(0, 0, 60, 60);
		FIntRect CreatureAt = FIntRect(1400, 0, 1500, 50);
		FIntRect ObjectAt = FIntRect(1500, 0, 1600, 50);
		int32 CreatureGuid = Npc;
		// Stage D3 1b: retail's windows by rectangle (None: a retail window that takes no item, as the chat), the loot window's
		// container, another new window, and retail's drag.
		TArray<TPair<FIntRect, ERetailKind>> RetailRects;
		int32 LootContainer = 0x70001000;
		FIntRect NewWindow = FIntRect(60, 0, 100, 40);
		FPersonalUIBackpackRetailDrag RetailDrag;
		int32 RetailCancels = 0;
		TArray<int32> SellListRemoved;
		TArray<int32> ShortcutsRemoved;
		/** Items outside the inventory (in the loot window's container). */
		TSet<int32> Outside;
		// Stage D5 1b.
		/** The client's selected object (the target bar shows it). */
		int32 ClientSelected = 0;
		/** An Action Deck slot on screen, and the items it took. */
		FIntRect DeckSlot = FIntRect(1200, 900, 1240, 940);
		TArray<int32> DeckBound;

		void Show() { PersonalUIBackpack::SetSnapshotForTests(&S); }

		void Remove(int32 Guid, FPersonalUIBackpackItem& Out)
		{
			for (FPersonalUIBackpackPack& Pack : S.Packs)
			{
				const int32 I = Pack.Items.IndexOfByPredicate([Guid](const FPersonalUIBackpackItem& It) { return It.Guid == Guid; });
				if (I != INDEX_NONE)
				{
					Out = Pack.Items[I];
					Pack.Items.RemoveAt(I);
					return;
				}
			}
			for (FPersonalUIBackpackItem& Worn : S.Worn)
			{
				if (Worn.Guid == Guid)
				{
					Out = Worn;
				}
			}
			for (FPersonalUIBackpackItem& Worn : S.Worn)
			{
				if (Worn.Guid == Guid)
				{
					Worn = FPersonalUIBackpackItem();
				}
			}
		}

		void Apply(const FStep& Step)
		{
			FPersonalUIBackpackItem It;
			switch (Step.Kind)
			{
			case EStepKind::Move:
				Remove(Step.Item, It);
				// An item from outside the inventory (the loot and chest window).
				if (It.Guid == 0 && Outside.Remove(Step.Item) > 0)
				{
					It = Item(Step.Item, TEXT("Chest Item"));
				}
				if (FPersonalUIBackpackPack* Pack = S.Packs.FindByPredicate([&Step](const FPersonalUIBackpackPack& P) { return P.Guid == Step.Target; }))
				{
					Pack->Items.Insert(It, FMath::Clamp(Step.Placement, 0, Pack->Items.Num()));
				}
				break;
			case EStepKind::Merge:
				// Stage D5: part of a stack (the split box) leaves the rest where it is.
				if (FPersonalUIBackpackItem* Part = [&]() -> FPersonalUIBackpackItem* { for (FPersonalUIBackpackPack& P : S.Packs) for (FPersonalUIBackpackItem& I : P.Items) if (I.Guid == Step.Item) return &I; return nullptr; }();
					Part && Step.Amount > 0 && Step.Amount < Part->Count)
				{
					Part->Count -= Step.Amount;
					It = *Part;
					It.Count = Step.Amount;
				}
				else
				{
					Remove(Step.Item, It);
				}
				for (FPersonalUIBackpackPack& Pack : S.Packs)
				{
					for (FPersonalUIBackpackItem& Other : Pack.Items)
					{
						if (Other.Guid == Step.Target)
						{
							Other.Count += FMath::Max(1, It.Count);
						}
					}
				}
				break;
			case EStepKind::PackOrder:
			{
				// Stage D5 1b: the pack to its place among the side packs, the others shift.
				const int32 From = S.PackIndex(Step.Item);
				if (From > 0)
				{
					const FPersonalUIBackpackPack Moved = S.Packs[From];
					S.Packs.RemoveAt(From);
					S.Packs.Insert(Moved, FMath::Clamp(1 + Step.Placement, 1, S.Packs.Num()));
				}
				break;
			}
			case EStepKind::PackGround:
			{
				// Second changes: the pack leaves the character with everything in it.
				const int32 From = S.PackIndex(Step.Item);
				if (From > 0)
				{
					S.Packs.RemoveAt(From);
				}
				break;
			}
			case EStepKind::Wield:
				Remove(Step.Item, It);
				for (int32 P = 0; P < S.Worn.Num(); ++P)
				{
					if ((PersonalUIBackpack::Places()[P].Mask & Step.Mask) != 0 && S.Worn[P].Guid == 0)
					{
						S.Worn[P] = It;
						break;
					}
				}
				break;
			case EStepKind::Drop:
			case EStepKind::Give:
			case EStepKind::World:
			{
				// Stage D5: part of a stack (the split box) leaves the rest.
				FPersonalUIBackpackItem* Part = nullptr;
				for (FPersonalUIBackpackPack& P : S.Packs)
				{
					for (FPersonalUIBackpackItem& I : P.Items)
					{
						Part = I.Guid == Step.Item ? &I : Part;
					}
				}
				if (Part && Step.Amount > 0 && Step.Amount < Part->Count)
				{
					Part->Count -= Step.Amount;
				}
				else
				{
					Remove(Step.Item, It);
				}
				break;
			}
			default:
				break;
			}
			// A move into a container that is not one of the packs (the loot window's): the item leaves the inventory.
			if (Step.Kind == EStepKind::Move && !S.FindPack(Step.Target))
			{
				Remove(Step.Item, It);
			}
			Show();
		}

		FPersonalUIBackpackEnv Env()
		{
			FPersonalUIBackpackEnv E;
			E.Facts.ValidLocations = [](int32 Guid) -> int64
			{
				// Two made-up wearables in the main backpack: item 10 a helm, item 11 a ring.
				if (Guid == 0x8000100A) return ACEEquipMask::HeadWear;
				if (Guid == 0x8000100B) return ACEEquipMask::FingerWearLeft | ACEEquipMask::FingerWearRight;
				return 0;
			};
			E.Sink.CanSend = [this](const FStep& Step) { return !CannotGo.Contains(Step.Item) && (FindItem(S, Step.Item).IsValid() || Outside.Contains(Step.Item) || S.FindPack(Step.Item)); };
			E.Sink.Send = [this](const FStep& Step) { Sent.Add(Step); PollsLeft = PollsToAnswer; };
			E.Sink.Poll = [this](const FStep& Step)
			{
				if (Refuse.Contains(Step.Item))
				{
					return EStepState::Refused;
				}
				if (Silent.Contains(Step.Item) || --PollsLeft > 0)
				{
					return EStepState::Pending;
				}
				Apply(Step);
				return EStepState::Done;
			};
			E.Sink.Chat = [this](const FString& Line) { ChatLines.Add(Line); };
			E.SelectObject = [this](int32 Guid)
			{
				Selected.Add(Guid);
				// Stage D5 1b: the client's selected object, which the target bar shows.
				ClientSelected = Guid;
				FPersonalUITargetSelection Sel;
				Sel.bValid = Guid != 0;
				Sel.Guid = Guid;
				Sel.Name = TEXT("selected");
				PersonalUITargetBar::SetSelectionForTests(Sel);
			};
			E.SelectedObject = [this] { return ClientSelected; };
			E.DropOnPluginSlot = [this](FVector2D At, int32 Item)
			{
				if (!DeckSlot.Contains(FIntPoint(FMath::FloorToInt(At.X), FMath::FloorToInt(At.Y))))
				{
					return false;
				}
				DeckBound.Add(Item);
				return true;
			};
			E.Use = [this](int32 Guid) { Used.Add(Guid); };
			E.Examine = [this](int32 Guid) { Examined.Add(Guid); };
			E.PickWorld = [this](FVector2D At)
			{
				FDropTarget T;
				const FIntPoint P(FMath::FloorToInt(At.X), FMath::FloorToInt(At.Y));
				if (CreatureAt.Contains(P))
				{
					T.Kind = EDropKind::Creature;
					T.Creature = CreatureGuid;
				}
				else
				{
					// Stage D3 1b: another object in the world.
					T.Kind = ObjectAt.Contains(P) ? EDropKind::WorldObject : EDropKind::Ground;
				}
				return T;
			};
			// Stage D3 1b: retail's windows (rectangles of the screen) and retail's drag.
			E.RetailAt = [this](FVector2D At)
			{
				FDropTarget T;
				const FIntPoint P(FMath::FloorToInt(At.X), FMath::FloorToInt(At.Y));
				for (const TPair<FIntRect, ERetailKind>& Each : RetailRects)
				{
					if (Each.Key.Contains(P) && Each.Value != ERetailKind::None)
					{
						T.Kind = EDropKind::Retail;
						T.RetailKind = Each.Value;
						T.Container = Each.Value == ERetailKind::Container ? LootContainer : 0;
						return T;
					}
				}
				return T;
			};
			E.IsOverRetailWindow = [this](FVector2D At)
			{
				const FIntPoint P(FMath::FloorToInt(At.X), FMath::FloorToInt(At.Y));
				return RetailRects.ContainsByPredicate([&P](const TPair<FIntRect, ERetailKind>& Each) { return Each.Key.Contains(P); });
			};
			E.IsOverNewWindow = [this](FVector2D At) { return NewWindow.Contains(FIntPoint(FMath::FloorToInt(At.X), FMath::FloorToInt(At.Y))); };
			E.GetRetailDrag = [this](FPersonalUIBackpackRetailDrag& Out) { Out = RetailDrag; return RetailDrag.Item != 0; };
			E.CancelRetailDrag = [this] { RetailDrag = FPersonalUIBackpackRetailDrag(); ++RetailCancels; };
			E.RemoveFromSellList = [this](int32 Guid) { SellListRemoved.Add(Guid); };
			E.RemoveShortcut = [this](int32 Slot) { ShortcutsRemoved.Add(Slot); };
			E.IsOverOtherWindow = [this](FVector2D At) { return OtherWindow.Contains(FIntPoint(FMath::FloorToInt(At.X), FMath::FloorToInt(At.Y))); };
			E.SelectedPlayer = [this] { return WorldPlayer; };
			E.NameOf = [](int32 Guid) { return Guid == OtherPlayer ? FString(TEXT("Friend")) : FString(TEXT("Someone")); };
			E.IsVendorOpen = [this] { return bVendor; };
			E.Ask = [this](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
			{
				Asked.Add(Form);
				Answer = MoveTemp(OnAnswer);
				return true;
			};
			E.SetBusyCursor = [this](bool bBusy) { bBusyCursor = bBusy; ++BusyCursorChanges; };
			E.Now = [this] { return Clock; };
			return E;
		}

		/** Ticks the actions until the series ends (or a number of ticks), 0.1 s apart. */
		void Run(int32 MaxTicks = 400)
		{
			for (int32 I = 0; I < MaxTicks && PersonalUIBackpack::IsBusy(); ++I)
			{
				Clock += 0.1;
				PersonalUIBackpack::TickActions();
			}
		}
	};

	/** A page in a main menu window on the made-up server's inventory, in a hit-test scene. */
	struct FActionScene
	{
		FFakeServer Server;
		FPersonalUIBackpackEnv EnvCopy;
		TUniquePtr<FHitScene> Scene;
		FString Id;
		TSharedPtr<SPersonalUIBackpackPage> Page;

		explicit FActionScene(FIntPoint Screen = FIntPoint(1600, 1000), bool bSplitHost = false)
		{
			PersonalUIScale::SetTestStep(100);
			Server.S = MakeActionInventory();
			EnvCopy = Server.Env();
			PersonalUIBackpack::SetEnvForTests(&EnvCopy);
			Server.Show();
			FPersonalUIDesk& D = PersonalUIWindows::Desk();
			D.SetScreen(Screen, 100);
			// Stage D5 1b: the split window over the windows, as on the modal layer.
			if (bSplitHost)
			{
				Scene = MakeUnique<FHitScene>(SNew(SOverlay) + SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]] + SOverlay::Slot()[PersonalUISplitWindow::Host()], Screen);
			}
			else
			{
				Scene = MakeUnique<FHitScene>(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
			}
			Id = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(100, 60));
			Scene->Paint();
			Page = PersonalUIBackpack::Pages().Last();
			Scene->Paint();
		}
		~FActionScene()
		{
			PersonalUIBackpack::SetEnvForTests(nullptr);
		}

		FIntPoint CenterOfSlot(int32 Pack, int32 Slot) { Scene->Paint(); return RectOf(Page->GetBlockSlot(Pack, Slot)).Min + FIntPoint(20, 20); }
		/** The middle of a piece, painted first (a piece built again since the last paint has its place only after one). */
		FIntPoint CenterOf(const TSharedPtr<SWidget>& Widget) { Scene->Paint(); const FIntRect R = RectOf(Widget); return R.Min + R.Size() / 2; }
		int32 ItemAt(int32 Pack, int32 Slot) const
		{
			const FPersonalUIBackpackPack* P = Current().FindPack(Pack);
			return P && P->Items.IsValidIndex(Slot) ? P->Items[Slot].Guid : 0;
		}
		/** A drag from a point to a point, as the mouse does it (the press became a drag, a move, the release). */
		void Drag(int32 Guid, FIntPoint From, FIntPoint To)
		{
			Scene->Paint();
			PersonalUIBackpack::BeginDrag(Guid, FVector2D(From));
			PersonalUIBackpack::DragTo(FVector2D(To));
			Scene->Paint();
			PersonalUIBackpack::DropAt(FVector2D(To));
			Scene->Paint();
		}
	};

	/** Stage D5 1b: a right click on a stack at a point and Split Stack in the host's menu; true when the split window opened. */
	bool OpenSplitFromMenu(FActionScene& A, FIntPoint At, const TSharedPtr<FPersonalUIBackpackSlotHost>& Host)
	{
		PersonalUIBackpack::ClearSelection(TEXT("test"));
		A.Scene->Click(At, EKeys::RightMouseButton);
		if (const TSharedPtr<SPersonalUIMenu> Menu = Host ? Host->GetMenu() : nullptr)
		{
			const int32 Row = Menu->GetItems().IndexOfByPredicate([](const FPersonalUIMenuItem& It) { return It.Text == TEXT("Split Stack"); });
			if (Row != INDEX_NONE)
			{
				Menu->Pick(Row);
			}
		}
		A.Scene->Paint();
		return PersonalUISplitWindow::IsOpen();
	}

	FString StepsOf(const TArray<FStep>& Sent)
	{
		TArray<FString> Out;
		for (const FStep& S : Sent)
		{
			Out.Add(S.Describe());
		}
		return FString::Join(Out, TEXT("; "));
	}

	FStep MakeStep(EStepKind Kind, int32 Item, int32 Target = 0, int32 Placement = 0, int64 Mask = 0, int32 Amount = 0)
	{
		FStep S;
		S.Kind = Kind;
		S.Item = Item;
		S.Target = Target;
		S.Placement = Placement;
		S.Mask = Mask;
		S.Amount = Amount;
		return S;
	}
}

// Selection: a click, Ctrl, Shift ranges inside a pack and across open blocks, Shift with Ctrl, no anchor, empty slots, clearing,
// the Escape order, Select All with closed packs.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackSelectionTest, "ACE.Personal.UI.Backpack.Selection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackSelectionTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("Selection.json"));
	// The rules alone.
	{
		FSelection Sel;
		const TArray<int32> Order = {1, 2, 3, 4, 5, 6, 7, 8};
		Sel.Click(3, false, false, Order);
		TestEqual(TEXT("a click selects the item alone"), Sel.Get(), TArray<int32>({3}));
		Sel.Click(5, false, false, Order);
		TestEqual(TEXT("another click: that one alone"), Sel.Get(), TArray<int32>({5}));
		Sel.Click(7, true, false, Order);
		TestEqual(TEXT("Ctrl adds"), Sel.Get(), TArray<int32>({5, 7}));
		Sel.Click(5, true, false, Order);
		TestEqual(TEXT("Ctrl takes out"), Sel.Get(), TArray<int32>({7}));
		TestEqual(TEXT("the item clicked last (Ctrl too) is the anchor"), Sel.GetAnchor(), 5);
		Sel.Click(2, false, true, Order);
		TestEqual(TEXT("Shift: the range from the anchor, both included, in the list's order"), Sel.Get(), TArray<int32>({2, 3, 4, 5}));
		Sel.Click(7, false, true, Order);
		TestEqual(TEXT("Shift again: from the same anchor"), Sel.Get(), TArray<int32>({5, 6, 7}));
		Sel.Click(1, false, false, Order);
		Sel.Click(8, true, false, Order);
		Sel.Click(6, true, true, Order);
		TestEqual(TEXT("Shift and Ctrl: the range added to the selection"), Sel.Get(), TArray<int32>({1, 8, 6, 7}));
		FSelection Fresh;
		Fresh.Click(4, false, true, Order);
		TestEqual(TEXT("Shift with no anchor: a plain click"), Fresh.Get(), TArray<int32>({4}));
		FSelection Gone;
		Gone.Click(99, false, false, Order);
		Gone.Click(4, false, true, Order);
		TestEqual(TEXT("Shift with an anchor not in the list (gone, its block closed): a plain click"), Gone.Get(), TArray<int32>({4}));
		Sel.Clear();
		TestTrue(TEXT("cleared"), Sel.IsEmpty() && Sel.GetAnchor() == 0);
	}

	// On the page: the list's order runs along a pack and on through the open blocks; empty slots are skipped.
	FActionScene A;
	const int32 PackGuid = Current().Packs[1].Guid;
	PersonalUIBackpack::SetPackOpen(PackGuid, true);
	A.Scene->Paint();
	TestEqual(TEXT("blocks: the main backpack and Pack"), Ids(A.Page->GetBlocks()), Ids({Player, PackGuid}));
	TestEqual(TEXT("the list's order: 38 + 5 items, no empty slot"), CurrentListOrder().Num(), 43);
	// A click on an item: selected alone, the client's selected object.
	A.Scene->Click(A.CenterOfSlot(Player, 3));
	TestEqual(TEXT("a click: the item alone"), Selection().Get(), TArray<int32>({A.ItemAt(Player, 3)}));
	TestEqual(TEXT("a click: the client's selected object"), A.Server.Selected.Num() ? A.Server.Selected.Last() : 0, A.ItemAt(Player, 3));
	TestEqual(TEXT("the slot shows the selection outline"), A.Page->GetBlockSlot(Player, 3)->GetOutlineName(), FName(TEXT("slot_selected")));
	TestTrue(TEXT("the slot next to it does not"), A.Page->GetBlockSlot(Player, 4)->GetOutlineName().IsNone());
	// Shift and click from the main backpack's 36th item to Pack's 2nd: along the rest of the main backpack and on into Pack.
	ItemClicked(A.ItemAt(Player, 35), false, false);
	ItemClicked(A.ItemAt(PackGuid, 1), false, true);
	TestEqual(TEXT("Shift across two open blocks: 3 items of the main backpack and 2 of Pack"), Selection().Get(),
		TArray<int32>({A.ItemAt(Player, 35), A.ItemAt(Player, 36), A.ItemAt(Player, 37), A.ItemAt(PackGuid, 0), A.ItemAt(PackGuid, 1)}));
	ItemClicked(A.ItemAt(Player, 0), true, false);
	TestEqual(TEXT("Ctrl adds one more"), Selection().Num(), 6);
	// A click on an empty slot clears the selection; so does one on the list's ground.
	A.Scene->Click(A.CenterOfSlot(Player, 60));
	TestTrue(TEXT("a click on an empty slot clears the selection"), Selection().IsEmpty());
	ItemClicked(A.ItemAt(Player, 2), false, false);
	{
		PersonalUIBackpack::SetPackOpen(PackGuid, false);
		PersonalUIBackpack::SetPackOpen(Player, false);
		PersonalUIBackpack::SetPackOpen(Current().Packs[2].Guid, true);
		A.Scene->Paint();
		const FIntRect Box = RectOf(A.Page->GetScrollBox());
		A.Scene->Click(FIntPoint(Box.Min.X + 200, Box.Max.Y - 20));
		TestTrue(TEXT("a click on the list's ground clears the selection"), Selection().IsEmpty());
		PersonalUIBackpack::SetPackOpen(Current().Packs[2].Guid, false);
		PersonalUIBackpack::SetPackOpen(Player, true);
		A.Scene->Paint();
	}
	// Escape: the selection first, then the window.
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	PersonalUIBackpack::TickActions();
	ItemClicked(A.ItemAt(Player, 2), false, false);
	TestTrue(TEXT("Escape with a selection: taken"), FPersonalNewInterface::HandleEscape(false));
	TestTrue(TEXT("Escape: the selection cleared"), Selection().IsEmpty());
	TestTrue(TEXT("Escape: the window is still open"), PersonalUIMenu::IsOpen(A.Id));
	TestTrue(TEXT("Escape with nothing selected: taken"), FPersonalNewInterface::HandleEscape(false));
	TestFalse(TEXT("Escape with nothing selected closes the window"), PersonalUIMenu::IsOpen(A.Id));
	// Select All: every item of exactly that kind in every pack, open or closed.
	const FString Id2 = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
	A.Scene->Paint();
	A.Page = PersonalUIBackpack::Pages().Last();
	A.Scene->Paint();
	const TArray<int32> Gems = SameKind(Current(), A.ItemAt(Player, 4));
	TestTrue(TEXT("the gems: three in the main backpack, more in packs 3 to 6 (closed)"), Gems.Num() > 3);
	TestTrue(TEXT("a menu opens on a gem"), A.Page->OpenMenuFor(A.ItemAt(Player, 4), FVector2D(300, 300)));
	PickRow(EMenuRow::SelectAll);
	TestEqual(TEXT("Select All: every gem, in closed packs too"), Selection().Num(), Gems.Num());
	for (int32 Guid : Gems)
	{
		TestTrue(TEXT("Select All: a gem selected"), Selection().IsSelected(Guid));
	}
	A.Page->CloseTip();
	PersonalUIMenu::Close(Id2, TEXT("test"));
	return true;
}

// The menu's rows for one item, a stack, several items, an item with and without others of its kind, a worn item.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackMenuTest, "ACE.Personal.UI.Backpack.Menu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackMenuTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("Menu.json"));
	FActionScene A;
	auto Rows = [&](TArray<int32> Guids)
	{
		TArray<FString> Out;
		for (const FMenuRowSpec& Row : MenuRows(Current(), OpenPacks(), Guids))
		{
			Out.Add(Row.bEnabled ? Row.Text : Row.Text + TEXT(" (not available)"));
		}
		return FString::Join(Out, TEXT(", "));
	};
	const int32 Single = A.ItemAt(Player, 0), Stack = A.ItemAt(Player, 2), Gem = A.ItemAt(Player, 4);
	TestEqual(TEXT("one item, alone of its kind"), Rows({Single}), FString(TEXT("Examine, Move to Pack, Protect Items")));
	TestEqual(TEXT("one item with others of its kind"), Rows({Gem}), FString(TEXT("Examine, Select All, Move to Pack, Protect Items")));
	TestEqual(TEXT("a stack (others of its kind too)"), Rows({Stack}), FString(TEXT("Examine, Select All, Split Stack, Move to Pack, Protect Items")));
	TestEqual(TEXT("a worn item"), Rows({int32(0x80003001)}), FString(TEXT("Examine, Move to Pack")));
	TestEqual(TEXT("several items"), Rows({Single, Stack, Gem}), FString(TEXT("Move to Pack, Protect Items")));
	OpenPacks().SetItemProtected(Single, true);
	TestEqual(TEXT("one protected item: Unprotect Items in place of Protect Items"), Rows({Single}), FString(TEXT("Examine, Move to Pack, Unprotect Items")));
	TestEqual(TEXT("a protected and an unprotected item: both rows"), Rows({Single, Gem}), FString(TEXT("Move to Pack, Protect Items, Unprotect Items")));
	OpenPacks().SetItemProtected(Single, false);
	// The page's menu: a right click on a selected item keeps the selection.
	ItemClicked(Single, false, false);
	ItemClicked(Gem, true, false);
	A.Scene->Click(A.CenterOfSlot(Player, 4), EKeys::RightMouseButton);
	TestEqual(TEXT("a right click on a selected item keeps the selection"), Selection().Num(), 2);
	TSharedPtr<SPersonalUIMenu> Menu = A.Page->GetMenu();
	if (TestTrue(TEXT("the menu opened"), Menu.IsValid()))
	{
		TestEqual(TEXT("the menu for two items: two rows"), Menu->GetItems().Num(), 2);
		TestFalse(TEXT("stone, not green"), Menu->IsGreen());
		Menu->OpenSub(0);
		TArray<FString> Packs;
		for (const FPersonalUIMenuItem& Item : Menu->GetSub()->GetItems())
		{
			Packs.Add(Item.Text);
		}
		TestEqual(TEXT("Move to Pack: the main backpack first, then every side pack by name"), FString::Join(Packs, TEXT(", ")), FString(TEXT("Backpack, Pack, Pack 2, Pack 3, Pack 4, Pack 5")));
	}
	A.Page->CloseTip();
	// A right click on an item not selected selects it alone.
	A.Scene->Click(A.CenterOfSlot(Player, 2), EKeys::RightMouseButton);
	TestEqual(TEXT("a right click on an item not selected selects it alone"), Selection().Get(), TArray<int32>({Stack}));
	Menu = A.Page->GetMenu();
	if (TestTrue(TEXT("the stack's menu opened"), Menu.IsValid()))
	{
		const int32 Split = Menu->GetItems().IndexOfByPredicate([](const FPersonalUIMenuItem& Item) { return Item.Text == TEXT("Split Stack"); });
		if (TestTrue(TEXT("Split Stack is there"), Split != INDEX_NONE))
		{
			// Stage D5: available; stage D5 1b: it opens the split window.
			TestTrue(TEXT("Split Stack is available"), Menu->GetRows()[Split]->CanAct());
			Menu->GetRows()[Split]->Click();
			TestTrue(TEXT("Split Stack opens the split window"), PersonalUISplitWindow::IsOpen() && PersonalUISplitWindow::Stack() == Stack);
			PersonalUISplitWindow::Close(TEXT("test"));
			A.Scene->Click(A.CenterOfSlot(Player, 2), EKeys::RightMouseButton);
			Menu = A.Page->GetMenu();
		}
		Menu->Pick(0);
		TestEqual(TEXT("Examine: the item examined"), A.Server.Examined.Num() ? A.Server.Examined.Last() : 0, Stack);
		TestFalse(TEXT("a row picked closes the menu"), A.Page->GetMenu().IsValid());
	}
	// Escape closes the menu first.
	A.Scene->Click(A.CenterOfSlot(Player, 2), EKeys::RightMouseButton);
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	PersonalUIBackpack::TickActions();
	TestTrue(TEXT("Escape: taken"), FPersonalNewInterface::HandleEscape(false));
	TestFalse(TEXT("Escape closes the menu first"), A.Page->GetMenu().IsValid());
	TestEqual(TEXT("Escape closed the menu, not the selection"), Selection().Num(), 1);
	// A click outside closes it too.
	A.Scene->Click(A.CenterOfSlot(Player, 2), EKeys::RightMouseButton);
	PersonalUIControls::HandlePressAt(FVector2D(A.CenterOfSlot(Player, 70)));
	TestFalse(TEXT("a click outside closes the menu"), A.Page->GetMenu().IsValid());
	return true;
}

// Drops: each target and what it sends; a single drop with no question and several with Drop Multiple Items?; give by drag for one
// item and nothing for several; the drop outline; no tooltip while dragging; no move on a click or a double click.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackDropsTest, "ACE.Personal.UI.Backpack.Drops",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackDropsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("Drops.json"));
	FActionScene A;
	const int32 PackGuid = Current().Packs[1].Guid;
	PersonalUIBackpack::SetPackOpen(PackGuid, true);
	A.Scene->Paint();

	// A click and a double click never move an item (a double click uses it as retail does); a drag starts past the threshold.
	{
		const int32 Guid = A.ItemAt(Player, 0);
		const TSharedPtr<SPersonalUIItemSlot> Slot = A.Page->GetBlockSlot(Player, 0);
		A.Scene->Click(A.CenterOfSlot(Player, 0));
		const FGeometry G = Slot->GetPaintSpaceGeometry();
		const FPointerEvent Press = FHitScene::Event(A.CenterOfSlot(Player, 0), EKeys::LeftMouseButton);
		Slot->OnMouseButtonDoubleClick(G, Press);
		Slot->OnMouseButtonUp(G, Press);
		TestEqual(TEXT("a double click uses the item"), A.Server.Used, TArray<int32>({Guid}));
		TestEqual(TEXT("a click and a double click send no move"), A.Server.Sent.Num(), 0);
		TestFalse(TEXT("a click and a double click start no drag"), IsDragging());
		Slot->OnMouseButtonDown(G, Press);
		const FVector2D Small = FVector2D(A.CenterOfSlot(Player, 0)) + FVector2D(SPersonalUIItemSlot::DragThresholdPx() - 1, 0.0);
		Slot->OnMouseMove(G, FPointerEvent(0, Small, Small, TSet<FKey>({EKeys::LeftMouseButton}), FKey(), 0.f, FModifierKeysState()));
		TestFalse(TEXT("a move under the threshold: no drag"), IsDragging());
		const FVector2D Far = FVector2D(A.CenterOfSlot(Player, 0)) + FVector2D(SPersonalUIItemSlot::DragThresholdPx() + 2, 0.0);
		Slot->OnMouseMove(G, FPointerEvent(0, Far, Far, TSet<FKey>({EKeys::LeftMouseButton}), FKey(), 0.f, FModifierKeysState()));
		TestTrue(TEXT("a move past the threshold: the drag starts"), IsDragging());
		TestEqual(TEXT("the drag carries the item pressed"), DragLead(), Guid);
		TestTrue(TEXT("a tooltip could open"), A.Page->ShowTipFor(A.Page->GetBlockSlot(Player, 2)));
		A.Scene->Paint();
		TestTrue(TEXT("no tooltip while an item is dragged"), A.Page->GetOpenTipText().IsEmpty());
		DragTo(FVector2D(A.CenterOfSlot(Player, 50)));
		A.Scene->Paint();
		TestEqual(TEXT("the slot under the pointer has the drop outline"), A.Page->GetBlockSlot(Player, 50)->GetOutlineName(), FName(TEXT("slot_drop")));
		DragTo(FVector2D(A.Server.ObjectAt.Min + FIntPoint(5, 5)));
		A.Scene->Paint();
		TestTrue(TEXT("over an object in the world: no outline"), A.Page->GetBlockSlot(Player, 50)->GetOutlineName().IsNone() && DragTarget().Kind == EDropKind::None);
		CancelDrag();
		Slot->OnMouseButtonUp(G, Press);
		TestEqual(TEXT("a cancelled drag sends nothing"), A.Server.Sent.Num(), 0);
	}
	{
		// Onto a slot of an open pack: there, never joining a stack of another kind.
		const int32 Guid = A.ItemAt(Player, 0);
		A.Drag(Guid, A.CenterOfSlot(Player, 0), A.CenterOfSlot(PackGuid, 10));
		A.Server.Run();
		TestEqual(TEXT("onto a slot of Pack: one move there"), StepsOf(A.Server.Sent), MakeStep(EStepKind::Move, Guid, PackGuid, 5).Describe());
		TestEqual(TEXT("the item is in Pack now"), FindItem(Current(), Guid).Pack, PackGuid);
		A.Server.Sent.Reset();
	}
	{
		// Onto a stack of the same kind: it joins the stack.
		const int32 From = A.ItemAt(Player, 1), Onto = A.ItemAt(Player, 2);
		A.Drag(From, A.CenterOfSlot(Player, 1), A.CenterOfSlot(Player, 2));
		A.Server.Run();
		TestEqual(TEXT("onto a stack of the same kind: a merge of the whole stack"), StepsOf(A.Server.Sent), MakeStep(EStepKind::Merge, From, Onto, 0, 0, 12).Describe());
		A.Server.Sent.Reset();
	}
	{
		// Onto a pack in the column: into it, at its end.
		const int32 Guid = A.ItemAt(Player, 0);
		const FPersonalUIBackpackPack& Third = Current().Packs[3];
		const int32 End = Third.Items.Num();
		A.Drag(Guid, A.CenterOfSlot(Player, 0), A.CenterOf(A.Page->GetPackSlot(3)));
		A.Server.Run();
		TestEqual(TEXT("onto a pack in the column: into it, at its end"), StepsOf(A.Server.Sent), MakeStep(EStepKind::Move, Guid, Current().Packs[3].Guid, End).Describe());
		A.Server.Sent.Reset();
	}
	{
		// Onto an equipment place or the model: worn. A place that does not take it: nothing.
		const int32 Helm = 0x8000100A, Ring = 0x8000100B;
		auto SlotOf = [&](int32 Guid) { return A.CenterOfSlot(Player, FindItem(Current(), Guid).Slot); };
		auto PlaceAt = [&](const TCHAR* Name) { return A.CenterOf(A.Page->GetPlace(PersonalUIBackpack::FindPlace(Name))); };
		A.Drag(Helm, SlotOf(Helm), PlaceAt(TEXT("Foot")));
		TestEqual(TEXT("onto a place that does not take it: nothing sent"), A.Server.Sent.Num(), 0);
		A.Drag(Helm, SlotOf(Helm), PlaceAt(TEXT("Head")));
		A.Server.Run();
		TestEqual(TEXT("onto its place: worn there"), StepsOf(A.Server.Sent), MakeStep(EStepKind::Wield, Helm, 0, 0, ACEEquipMask::HeadWear).Describe());
		A.Server.Sent.Reset();
		A.Drag(Ring, SlotOf(Ring), A.CenterOf(A.Page->GetModelBox()));
		A.Server.Run();
		TestEqual(TEXT("onto the model: worn where it goes"), StepsOf(A.Server.Sent), MakeStep(EStepKind::Wield, Ring, 0, 0, ACEEquipMask::FingerWearLeft | ACEEquipMask::FingerWearRight).Describe());
		A.Server.Sent.Reset();
		// A worn item onto a pack slot: taken off into it; onto a pack: into that pack.
		A.Scene->Paint();
		const int32 End = Current().Packs[0].Items.Num();
		A.Drag(Helm, PlaceAt(TEXT("Head")), A.CenterOfSlot(Player, 60));
		A.Server.Run();
		TestEqual(TEXT("a worn item onto a pack slot: taken off into it"), StepsOf(A.Server.Sent), MakeStep(EStepKind::Move, Helm, Player, FMath::Min(60, End)).Describe());
		A.Server.Sent.Reset();
		A.Scene->Paint();
		A.Drag(0x80003001, PlaceAt(TEXT("Chest")), A.CenterOf(A.Page->GetPackSlot(2)));
		A.Server.Run();
		TestEqual(TEXT("a worn item onto a pack: taken off into it"), A.Server.Sent.Num() == 1 ? A.Server.Sent[0].Target : 0, Current().Packs[2].Guid);
		A.Server.Sent.Reset();
	}
	{
		// Onto the world: a single item goes to retail's own world drop (no question); several asked first; onto another window:
		// nothing (stage D3 1b).
		const int32 Guid = A.ItemAt(Player, 0);
		ItemClicked(Guid, false, false);
		const int32 Amt = FMath::Max(1, FindItem(Current(), Guid).Item->Count);
		A.Drag(Guid, A.CenterOfSlot(Player, 0), FIntPoint(1300, 950));
		TestEqual(TEXT("a single item onto the ground: no question"), A.Server.Asked.Num(), 0);
		A.Server.Run();
		FStep World = MakeStep(EStepKind::World, Guid, 0, 0, 0, Amt);
		World.Point = FVector2D(1300, 950);
		TestEqual(TEXT("a single item onto the ground: retail's world drop with that item, amount and point"), StepsOf(A.Server.Sent), World.Describe());
		A.Server.Sent.Reset();
		ItemClicked(A.ItemAt(Player, 0), false, false);
		ItemClicked(A.ItemAt(Player, 1), true, false);
		A.Drag(A.ItemAt(Player, 0), A.CenterOfSlot(Player, 0), FIntPoint(1300, 950));
		TestEqual(TEXT("several onto the ground: one question"), A.Server.Asked.Num(), 1);
		TestEqual(TEXT("the question"), A.Server.Asked.Num() ? A.Server.Asked[0].Text : FString(), FString(TEXT("Drop Multiple Items?")));
		TestEqual(TEXT("nothing sent before the answer"), A.Server.Sent.Num(), 0);
		if (A.Server.Answer) A.Server.Answer(TEXT("Cancel"));
		TestFalse(TEXT("Cancel: nothing starts"), IsBusy());
		A.Drag(A.ItemAt(Player, 0), A.CenterOfSlot(Player, 0), FIntPoint(1300, 950));
		if (A.Server.Answer) A.Server.Answer(TEXT("Drop"));
		A.Server.Run();
		TestEqual(TEXT("Drop: both dropped, one at a time"), StepsOf(A.Server.Sent).Contains(TEXT("drop")) ? A.Server.Sent.Num() : 0, 2);
		A.Server.Sent.Reset();
		ItemClicked(A.ItemAt(Player, 0), false, false);
		A.Drag(A.ItemAt(Player, 0), A.CenterOfSlot(Player, 0), FIntPoint(10, 10));
		TestEqual(TEXT("onto another window: nothing"), A.Server.Sent.Num(), 0);
	}
	{
		// Onto a player or NPC: one item given; several: nothing. Another object takes nothing.
		const int32 Guid = A.ItemAt(Player, 0);
		ItemClicked(Guid, false, false);
		const int32 Amt = FMath::Max(1, FindItem(Current(), Guid).Item->Count);
		A.Drag(Guid, A.CenterOfSlot(Player, 0), A.Server.CreatureAt.Min + FIntPoint(5, 5));
		A.Server.Run();
		FStep World = MakeStep(EStepKind::World, Guid, 0, 0, 0, Amt);
		World.Point = FVector2D(A.Server.CreatureAt.Min + FIntPoint(5, 5));
		TestEqual(TEXT("one item onto an NPC: retail's world drop there (it gives)"), StepsOf(A.Server.Sent), World.Describe());
		A.Server.Sent.Reset();
		ItemClicked(A.ItemAt(Player, 0), false, false);
		ItemClicked(A.ItemAt(Player, 1), true, false);
		const int32 Asked = A.Server.Asked.Num();
		A.Drag(A.ItemAt(Player, 0), A.CenterOfSlot(Player, 0), A.Server.CreatureAt.Min + FIntPoint(5, 5));
		TestEqual(TEXT("several onto an NPC: nothing"), A.Server.Sent.Num() + (A.Server.Asked.Num() - Asked), 0);
		TestFalse(TEXT("several onto an NPC: nothing starts"), IsBusy());
		// Another object: one item to retail's world drop (use-with, a stack, a container's rule); several: nothing.
		ItemClicked(A.ItemAt(Player, 0), false, false);
		ItemClicked(A.ItemAt(Player, 1), true, false);
		A.Drag(A.ItemAt(Player, 0), A.CenterOfSlot(Player, 0), A.Server.ObjectAt.Min + FIntPoint(5, 5));
		TestEqual(TEXT("several onto another object: nothing"), A.Server.Sent.Num(), 0);
		const int32 One = A.ItemAt(Player, 0);
		ItemClicked(One, false, false);
		A.Drag(One, A.CenterOfSlot(Player, 0), A.Server.ObjectAt.Min + FIntPoint(5, 5));
		A.Server.Run();
		TestTrue(TEXT("one item onto another object: retail's world drop"), A.Server.Sent.Num() == 1 && A.Server.Sent[0].Kind == EStepKind::World && A.Server.Sent[0].Item == One);
		A.Server.Sent.Reset();
	}
	{
		// A drag on a selected item moves the whole selection, in the list's order, from the slot on.
		ItemClicked(A.ItemAt(Player, 5), false, false);
		ItemClicked(A.ItemAt(Player, 7), true, false);
		const int32 First = A.ItemAt(Player, 5), Second = A.ItemAt(Player, 7);
		A.Scene->Paint();
		PersonalUIBackpack::BeginDrag(Second, FVector2D(A.CenterOfSlot(Player, 7)));
		TestEqual(TEXT("the dragged piece: the first of the selection"), DragLead(), First);
		TestEqual(TEXT("with the number of items"), DragCount(), 2);
		PersonalUIBackpack::DragTo(FVector2D(A.CenterOfSlot(PackGuid, 0)));
		PersonalUIBackpack::DropAt(FVector2D(A.CenterOfSlot(PackGuid, 0)));
		A.Server.Run();
		TestEqual(TEXT("both moved into Pack from its first slot"), StepsOf(A.Server.Sent),
			MakeStep(EStepKind::Move, First, PackGuid, 0).Describe() + TEXT("; ") + MakeStep(EStepKind::Move, Second, PackGuid, 1).Describe());
	}
	return true;
}

// Protection: single items, Protect Pack, worn items, leaving a protected pack, Show Protected Items, the saved file.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackProtectionTest, "ACE.Personal.UI.Backpack.Protection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackProtectionTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("Protection.json"));
	FActionScene A;
	const int32 PackGuid = Current().Packs[1].Guid;
	PersonalUIBackpack::SetPackOpen(PackGuid, true);
	A.Scene->Paint();
	const int32 One = A.ItemAt(Player, 0), Two = A.ItemAt(Player, 1);
	ItemClicked(One, false, false);
	PickRow(EMenuRow::Protect);
	TestTrue(TEXT("Protect Items: the item is protected"), IsProtected(Current(), OpenPacks(), One));
	TestFalse(TEXT("its neighbor is not"), IsProtected(Current(), OpenPacks(), Two));
	Selection().Clear();
	A.Scene->Paint();
	// After-merge build 1: the protection mark in place of the orange square.
	TestTrue(TEXT("a protected item shows the protection mark, no outline"), A.Page->GetBlockSlot(Player, 0)->IsMarkShown() && A.Page->GetBlockSlot(Player, 0)->GetOutlineName().IsNone());
	ItemClicked(One, false, false);
	TestEqual(TEXT("a selected protected item shows the selection"), A.Page->GetBlockSlot(Player, 0)->GetOutlineName(), FName(TEXT("slot_selected")));
	TestTrue(TEXT("and the mark"), A.Page->GetBlockSlot(Player, 0)->IsMarkShown());
	PickRow(EMenuRow::Unprotect);
	TestFalse(TEXT("Unprotect Items"), IsProtected(Current(), OpenPacks(), One));
	PickRow(EMenuRow::Protect);
	Selection().Clear();
	// Worn items are always protected, without an outline.
	TestTrue(TEXT("a worn item is protected"), IsProtected(Current(), OpenPacks(), 0x80003001));
	TestTrue(TEXT("a worn item has no outline and no mark"), A.Page->GetPlaceSlot(PersonalUIBackpack::FindPlace(TEXT("Chest")))->GetOutlineName().IsNone()
		&& !A.Page->GetPlaceSlot(PersonalUIBackpack::FindPlace(TEXT("Chest")))->IsMarkShown());
	// Protect Pack: everything in it, while on. Automation build 1: no gem on the heading; the row of the pack's right click.
	TestEqual(TEXT("pack menu: Protect Pack while not protected"), PackProtectRow(PackGuid), FString(TEXT("Protect Pack")));
	SetPackProtected(PackGuid, true);
	TestTrue(TEXT("Protect Pack on"), IsPackProtected(PackGuid));
	for (const FPersonalUIBackpackItem& It : Current().Packs[1].Items)
	{
		TestTrue(TEXT("an item in the protected pack is protected"), IsProtected(Current(), OpenPacks(), It.Guid));
	}
	A.Scene->Paint();
	TestTrue(TEXT("its items show the mark"), A.Page->GetBlockSlot(PackGuid, 0)->IsMarkShown());
	TestTrue(TEXT("the packs column: the mark on the protected pack, no orange square"), A.Page->GetPackSlot(1)->IsMarkShown() && A.Page->GetPackSlot(1)->GetOutlineName() != FName(TEXT("slot_protected")));
	TestFalse(TEXT("the packs column: the main pack (not protected) has no mark"), A.Page->GetPackSlot(0)->IsMarkShown());
	// After-merge build 1: a right click on a pack: Unprotect Pack while protected, Protect Pack while not.
	TestEqual(TEXT("pack menu: Unprotect Pack"), PackProtectRow(PackGuid), FString(TEXT("Unprotect Pack")));
	TestEqual(TEXT("pack menu: the main pack gets it"), PackProtectRow(Player), FString(TEXT("Protect Pack")));
	// After-merge build 1: the Shortcut Menu's and Auxiliary Menu's rule (an item the snapshot may not know: the client's container).
	TestTrue(TEXT("shortcut: an item in the protected pack"), IsItemShownProtectedAt(A.ItemAt(PackGuid, 0), 0, false));
	TestTrue(TEXT("shortcut: an item not in the snapshot, in the protected pack"), IsItemShownProtectedAt(0x7FFF0001, PackGuid, false));
	TestFalse(TEXT("shortcut: an item not in the snapshot, in another pack"), IsItemShownProtectedAt(0x7FFF0001, Player, false));
	TestFalse(TEXT("shortcut: worn"), IsItemShownProtectedAt(0x7FFF0001, PackGuid, true));
	// An item that leaves the protected pack is no longer protected (unless marked itself).
	const int32 Leaver = A.ItemAt(PackGuid, 0);
	ItemClicked(Leaver, false, false);
	PickRow(EMenuRow::MoveToPack, Player);
	A.Server.Run();
	TestEqual(TEXT("the item moved to the main backpack"), FindItem(Current(), Leaver).Pack, Player);
	TestFalse(TEXT("out of the protected pack: not protected"), IsProtected(Current(), OpenPacks(), Leaver));
	// Protection does not stop moving: Move to Pack moves a protected item too.
	ItemClicked(One, false, false);
	PickRow(EMenuRow::MoveToPack, PackGuid);
	A.Server.Run();
	TestEqual(TEXT("a protected item moves by Move to Pack"), FindItem(Current(), One).Pack, PackGuid);
	// Show Protected Items: on at first; off hides the outlines.
	Selection().Clear();
	const TSharedPtr<SPersonalUIGem> Show = A.Page->GetLargeGem(4);
	TestTrue(TEXT("Show Protected Items is on at first"), Show->IsOn());
	Show->Click();
	A.Scene->Paint();
	TestFalse(TEXT("Show Protected Items off"), IsShowProtected());
	TestTrue(TEXT("off: no outline and no mark"), A.Page->GetBlockSlot(PackGuid, 0)->GetOutlineName().IsNone() && !A.Page->GetBlockSlot(PackGuid, 0)->IsMarkShown());
	// After-merge build 1, step 9: which items show the mark is worked out once per change, not on every frame for every slot.
	{
		A.Scene->Paint();
		const int32 Before = ShownProtectedUpdatesForTests();
		A.Scene->Paint();
		A.Scene->Paint();
		A.Scene->Paint();
		TestEqual(TEXT("frames with no change: the protected items not worked out again"), ShownProtectedUpdatesForTests(), Before);
		Show->Click();
		Show->Click();
		A.Scene->Paint();
		TestEqual(TEXT("a change: worked out once"), ShownProtectedUpdatesForTests(), Before + 1);
		A.Scene->Paint();
		TestEqual(TEXT("then not again"), ShownProtectedUpdatesForTests(), Before + 1);
	}
	// Fixes after build 1, step 4: the large gems' availability walks the selection once per change of the selection or the snapshot.
	{
		A.Scene->Paint();
		const int32 Before = GemSelectionUpdatesForTests();
		A.Scene->Paint();
		A.Scene->Paint();
		A.Scene->Paint();
		TestEqual(TEXT("gems: frames with no change do not walk the selection"), GemSelectionUpdatesForTests(), Before);
		ItemClicked(A.ItemAt(PackGuid, 0), false, false);
		A.Scene->Paint();
		TestEqual(TEXT("gems: a new selection is walked once"), GemSelectionUpdatesForTests(), Before + 1);
		A.Scene->Paint();
		A.Scene->Paint();
		TestEqual(TEXT("gems: then not again"), GemSelectionUpdatesForTests(), Before + 1);
		Selection().Clear();
	}
	TestTrue(TEXT("off: still protected"), IsProtected(Current(), OpenPacks(), A.ItemAt(PackGuid, 0)));
	// Saved per server and character with the open packs.
	{
		FOpenPacks Saved;
		Saved.Load(PersonalUIBackpack::SavePath());
		Saved.SetCharacter(FOpenPacks::Key(Current().Server, Current().Character));
		TestTrue(TEXT("saved: the marked item"), Saved.IsItemProtected(One));
		TestTrue(TEXT("saved: the protected pack"), Saved.IsPackProtected(PackGuid));
		TestFalse(TEXT("saved: Show Protected Items off"), Saved.IsShowProtected());
		TestTrue(TEXT("saved: the open packs too"), Saved.Blocks(Current()).Contains(PackGuid));
		Saved.SetCharacter(FOpenPacks::Key(TEXT("Other Server"), Current().Character));
		TestFalse(TEXT("another server: nothing protected"), Saved.IsItemProtected(One) || Saved.IsPackProtected(PackGuid));
		TestTrue(TEXT("another server: Show Protected Items on"), Saved.IsShowProtected());
		// An item that no longer exists is dropped from the file.
		FPersonalUIBackpackSnapshot Without = Current();
		Saved.SetCharacter(FOpenPacks::Key(Without.Server, Without.Character));
		for (FPersonalUIBackpackPack& P : Without.Packs)
		{
			P.Items.RemoveAll([One](const FPersonalUIBackpackItem& It) { return It.Guid == One; });
		}
		TestTrue(TEXT("a gone item: dropped"), Saved.DropMissingProtection(Without));
		TestFalse(TEXT("a gone item: no longer kept"), Saved.IsItemProtected(One));
		TestTrue(TEXT("the pack that is there stays"), Saved.IsPackProtected(PackGuid));
		TestFalse(TEXT("nothing more to drop"), Saved.DropMissingProtection(Without));
	}
	return true;
}

// The large gems: their names and order, when each is available, what Give All and Give Selected take and skip, and the Give All
// question. Autopack (2026-12-08): Sell Selected is gone; the pyreal gem is Global Inventory, not available; the Autopack gem is first.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackGemsTest, "ACE.Personal.UI.Backpack.Gems",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackGemsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("Gems.json"));
	FActionScene A;
	const TSharedPtr<SPersonalUIGem> Select = A.Page->GetTargetGem(), Pack = A.Page->GetLargeGem(0), Global = A.Page->GetLargeGem(1), GiveSel = A.Page->GetLargeGem(2), GiveAllGem = A.Page->GetLargeGem(3);
	TestEqual(TEXT("the large gems' names in order"), FString::Join(SPersonalUIBackpackPage::LargeGemNames(), TEXT(", ")), FString(TEXT("Autopack, Global Inventory, Give Selected, Give All, Show Protected Items")));
	TestEqual(TEXT("the first large gem's tooltip"), A.Page->TipFor(Pack), FString(TEXT("Autopack")));
	TestEqual(TEXT("the second large gem's tooltip"), A.Page->TipFor(Global), FString(TEXT("Global Inventory")));
	TestEqual(TEXT("the third large gem's tooltip"), A.Page->TipFor(GiveSel), FString(TEXT("Give Selected")));
	TestTrue(TEXT("the Autopack gem has its own sign"), Pack->GetSymbolName().ToString().Contains(TEXT("autopack")));
	TestTrue(TEXT("Global Inventory keeps the pyreal sign"), Global->GetSymbolName().ToString().Contains(TEXT("sell_all")));
	TestTrue(TEXT("the order from the left: Autopack, Global Inventory, Give Selected, Give All"), (A.Scene->Paint(), RectOf(Pack).Min.X < RectOf(Global).Min.X && RectOf(Global).Min.X < RectOf(GiveSel).Min.X && RectOf(GiveSel).Min.X < RectOf(GiveAllGem).Min.X));
	TestTrue(TEXT("Global Inventory is available (plan 43)"), (A.Scene->Paint(), Global->IsEnabled()));
	TestTrue(TEXT("the Autopack gem is available"), (A.Scene->Paint(), Pack->IsEnabled()));
	TestFalse(TEXT("no player selected: Select Target not available"), (A.Scene->Paint(), Select->IsEnabled()));
	TestFalse(TEXT("no target: Give Selected not available"), (A.Scene->Paint(), GiveSel->IsEnabled()));
	TestFalse(TEXT("no target: Give All not available"), (A.Scene->Paint(), GiveAllGem->IsEnabled()));
	TestEqual(TEXT("the name box: Target Player"), A.Page->GetTargetBoxText(), FString(TEXT("Target Player")));
	A.Server.WorldPlayer = OtherPlayer;
	TestTrue(TEXT("a player selected: Select Target available"), (A.Scene->Paint(), Select->IsEnabled()));
	A.Scene->Paint(); Select->Click();
	TestEqual(TEXT("Select Target writes the name"), A.Page->GetTargetBoxText(), FString(TEXT("Friend")));
	TestTrue(TEXT("a target: Give All available"), (A.Scene->Paint(), GiveAllGem->IsEnabled()));
	TestFalse(TEXT("a target, nothing selected: Give Selected not available"), (A.Scene->Paint(), GiveSel->IsEnabled()));
	A.Server.WorldPlayer = 0;
	TestTrue(TEXT("the target stays when the world selection goes"), (A.Scene->Paint(), GiveAllGem->IsEnabled()));

	// Protection: one item marked, Pack protected.
	const int32 PackGuid = Current().Packs[1].Guid;
	OpenPacks().SetItemProtected(A.ItemAt(Player, 0), true);
	OpenPacks().SetPackProtected(PackGuid, true);
	const TArray<int32> Unprotected = UnprotectedItems(Current(), OpenPacks());
	TestEqual(TEXT("unprotected: every packed item less the marked one and Pack's five"), Unprotected.Num(), PackedItems(Current()).Num() - 6);
	TestFalse(TEXT("unprotected: not the marked item"), Unprotected.Contains(A.ItemAt(Player, 0)));
	TestFalse(TEXT("unprotected: no worn item"), Unprotected.Contains(0x80003001));

	// Give Selected: the selected items, protected ones included, no question.
	ItemClicked(A.ItemAt(Player, 0), false, false);
	ItemClicked(A.ItemAt(Player, 1), true, false);
	TestTrue(TEXT("a target and a selection: Give Selected available"), (A.Scene->Paint(), GiveSel->IsEnabled()));
	A.Scene->Paint(); GiveSel->Click();
	TestEqual(TEXT("Give Selected: no question"), A.Server.Asked.Num(), 0);
	A.Server.Run();
	TestEqual(TEXT("Give Selected: both, the protected one too"), A.Server.Sent.Num(), 2);
	TestTrue(TEXT("Give Selected: to the target"), A.Server.Sent.Num() == 2 && A.Server.Sent[0].Kind == EStepKind::Give && A.Server.Sent[0].Target == OtherPlayer);
	A.Server.Sent.Reset();
	// Give All: asked first, every unprotected item.
	const int32 Count = UnprotectedItems(Current(), OpenPacks()).Num();
	A.Scene->Paint(); GiveAllGem->Click();
	TestEqual(TEXT("Give All: the question"), A.Server.Asked.Num() ? A.Server.Asked.Last().Text : FString(), GiveAllQuestion(Count, TEXT("Friend")));
	TestEqual(TEXT("Give All: the question's text"), GiveAllQuestion(23, TEXT("Friend")), FString(TEXT("Give 23 items to Friend?")));
	TestEqual(TEXT("Give All: the window's buttons"), A.Server.Asked.Num() ? FString::Join(A.Server.Asked.Last().Buttons, TEXT(", ")) : FString(), FString(TEXT("Cancel, Give")));
	if (A.Server.Answer) A.Server.Answer(TEXT("Cancel"));
	TestEqual(TEXT("Give All cancelled: nothing given"), A.Server.Sent.Num(), 0);
	A.Scene->Paint(); GiveAllGem->Click();
	if (A.Server.Answer) A.Server.Answer(TEXT("Give"));
	A.Server.Run(4000);
	TestEqual(TEXT("Give All: every unprotected item"), A.Server.Sent.Num(), Count);
	TestEqual(TEXT("Give All: Pack's protected items stay"), Current().Packs[1].Items.Num(), 5);
	TestEqual(TEXT("Give All: the main backpack is empty but for nothing protected"), Current().Packs[0].Items.Num(), 0);
	A.Server.Sent.Reset();
	// Autopack (2026-12-08): Sell Selected is gone. With a vendor open and items selected, the pyreal gem stays not available, a click
	// on it starts nothing, and nothing goes into the sell list.
	A.Server.S = MakeActionInventory();
	A.Server.Show();
	A.Server.bVendor = true;
	Selection().Set({A.ItemAt(Player, 0), A.ItemAt(Player, 3)});
	TestTrue(TEXT("a vendor and a selection: the pyreal gem available (plan 43)"), (A.Scene->Paint(), Global->IsEnabled()));
	A.Scene->Paint(); Global->Click();
	A.Server.Run(4000);
	TestFalse(TEXT("Sell Selected gone: a click on the pyreal gem starts nothing"), IsBusy());
	TestEqual(TEXT("Sell Selected gone: nothing sent to the sell list"), A.Server.Sent.Num(), 0);
	TestFalse(TEXT("Sell Selected gone: no large gem has its name"), FString::Join(SPersonalUIBackpackPage::LargeGemNames(), TEXT(", ")).Contains(TEXT("Sell Selected")));
	A.Server.bVendor = false;
	return true;
}

// The queue: one at a time in order, a refusal, a time limit, Escape, the progress text for each kind, no hourglass for one item,
// actions waiting while it runs, the chat line.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackQueueTest, "ACE.Personal.UI.Backpack.Queue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackQueueTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("Queue.json"));
	FActionScene A;
	const int32 PackGuid = Current().Packs[1].Guid;
	TArray<int32> Items;
	for (int32 I = 0; I < 6; ++I)
	{
		Items.Add(A.ItemAt(Player, I));
	}
	Selection().Set(Items);
	A.Server.PollsToAnswer = 3;
	PickRow(EMenuRow::MoveToPack, PackGuid);
	TestTrue(TEXT("a series of six runs"), IsBusy());
	PersonalUIBackpack::TickActions();
	TestTrue(TEXT("the hourglass is on"), A.Server.bBusyCursor);
	TestEqual(TEXT("the progress text"), ProgressText(), FString(TEXT("Moving Items: 1 of 6")));
	TestEqual(TEXT("one step sent at a time"), A.Server.Sent.Num(), 1);
	A.Server.Clock += 0.1;
	PersonalUIBackpack::TickActions();
	TestEqual(TEXT("not answered yet: no second step"), A.Server.Sent.Num(), 1);
	// Actions wait while it runs: a click, a drag, the menu, a gem, a double click.
	ItemClicked(A.ItemAt(Player, 20), false, false);
	TestEqual(TEXT("a click waits"), Selection().Num(), 6);
	TestFalse(TEXT("a drag waits"), BeginDrag(A.ItemAt(Player, 20), FVector2D(300, 300)));
	TestFalse(TEXT("the menu waits"), A.Page->OpenMenuFor(A.ItemAt(Player, 20), FVector2D(300, 300)));
	A.Scene->Paint();
	TestTrue(TEXT("Protect Pack waits: no row on a pack's right click"), PackProtectRow(Player).IsEmpty());
	ItemDoubleClicked(A.ItemAt(Player, 20));
	TestEqual(TEXT("a double click waits"), A.Server.Used.Num(), 0);
	A.Server.Clock += 0.1;
	PersonalUIBackpack::TickActions();
	TestEqual(TEXT("answered: the second step"), A.Server.Sent.Num(), 2);
	TestEqual(TEXT("the progress text follows"), ProgressText(), FString(TEXT("Moving Items: 2 of 6")));
	A.Server.Run();
	TestFalse(TEXT("the series ended"), IsBusy());
	TestFalse(TEXT("the hourglass is off"), A.Server.bBusyCursor);
	TestEqual(TEXT("the hourglass on once and off once"), A.Server.BusyCursorChanges, 2);
	TArray<int32> Order;
	for (const FStep& S : A.Server.Sent)
	{
		Order.Add(S.Item);
	}
	TestEqual(TEXT("in the inventory's order"), Order, Items);
	TestEqual(TEXT("all went: no chat line"), A.Server.ChatLines.Num(), 0);

	// A refusal, an item gone, an item never answered: skipped; the chat line says how many went.
	A.Server.Sent.Reset();
	Selection().Set({Items[0], Items[1], Items[2], Items[3]});
	A.Server.Refuse.Add(Items[1]);
	A.Server.CannotGo.Add(Items[2]);
	A.Server.Silent.Add(Items[3]);
	PickRow(EMenuRow::MoveToPack, Player);
	const double Start = A.Server.Clock;
	A.Server.Run();
	TestEqual(TEXT("the item that cannot go was not sent"), A.Server.Sent.Num(), 3);
	TestTrue(TEXT("the item never answered waited for the time limit"), A.Server.Clock - Start >= FQueue::TimeLimitSeconds);
	TestEqual(TEXT("the chat line"), A.Server.ChatLines.Num() ? A.Server.ChatLines.Last() : FString(), FString(TEXT("1 of 4 items moved.")));
	TestTrue(TEXT("the queue's log names the refusal"), Queue().GetLog().ContainsByPredicate([](const FString& L) { return L.Contains(TEXT("refused")); }));
	TestTrue(TEXT("the queue's log names the time limit"), Queue().GetLog().ContainsByPredicate([](const FString& L) { return L.Contains(TEXT("no answer in time")); }));
	A.Server.Refuse.Reset();
	A.Server.CannotGo.Reset();
	A.Server.Silent.Reset();

	// Escape stops the series after the step in progress.
	A.Server.Sent.Reset();
	A.Server.ChatLines.Reset();
	TArray<int32> Five;
	for (int32 I = 10; I < 15; ++I)
	{
		Five.Add(A.ItemAt(Player, I));
	}
	Selection().Set(Five);
	PickRow(EMenuRow::MoveToPack, PackGuid);
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	PersonalUIBackpack::TickActions();
	TestTrue(TEXT("Escape during a series: taken"), FPersonalNewInterface::HandleEscape(false));
	TestTrue(TEXT("Escape: the step in progress goes on"), IsBusy());
	A.Server.Run();
	TestEqual(TEXT("Escape: only the step in progress was sent"), A.Server.Sent.Num(), 1);
	TestEqual(TEXT("Escape: the chat line"), A.Server.ChatLines.Num() ? A.Server.ChatLines.Last() : FString(), FString(TEXT("1 of 5 items moved.")));
	TestEqual(TEXT("Escape did not clear the selection"), Selection().Num(), 5);

	// One item: neither the hourglass nor the progress tooltip (after the stopped series' 0.3 s have passed).
	A.Server.Clock += 1.0;
	PersonalUIBackpack::TickActions();
	A.Server.BusyCursorChanges = 0;
	Selection().Set({A.ItemAt(Player, 20)});
	PickRow(EMenuRow::MoveToPack, PackGuid);
	PersonalUIBackpack::TickActions();
	TestTrue(TEXT("one item: a series runs"), IsBusy());
	TestTrue(TEXT("one item: no progress tooltip"), ProgressText().IsEmpty());
	TestEqual(TEXT("one item: no hourglass"), A.Server.BusyCursorChanges, 0);
	A.Server.Run();

	// The progress text of each kind.
	TestEqual(TEXT("moves"), PersonalUIBackpack::ProgressText(ESeries::Move, 4, 23), FString(TEXT("Moving Items: 4 of 23")));
	TestEqual(TEXT("gives"), PersonalUIBackpack::ProgressText(ESeries::Give, 4, 23), FString(TEXT("Giving Items: 4 of 23")));
	TestEqual(TEXT("sells"), PersonalUIBackpack::ProgressText(ESeries::Sell, 4, 23), FString(TEXT("Adding Items: 4 of 23")));
	TestEqual(TEXT("drops"), PersonalUIBackpack::ProgressText(ESeries::Drop, 4, 23), FString(TEXT("Dropping Items: 4 of 23")));
	TestEqual(TEXT("the chat line for gives"), SkippedLine(ESeries::Give, 2, 3), FString(TEXT("2 of 3 items given.")));
	// The floating piece at the pointer shows the progress tooltip while a series of several runs.
	{
		const TSharedRef<SWidget> Float = MakeCursorFloat();
		FHitScene FloatScene(Float, FIntPoint(1600, 1000));
		Selection().Set({A.ItemAt(Player, 0), A.ItemAt(Player, 1)});
		PickRow(EMenuRow::MoveToPack, PackGuid);
		FloatScene.Paint();
		auto Pieces = [&Float]() -> int32
		{
			FChildren* Scaler = Float->GetChildren();
			const TSharedRef<SWidget> Inner = Scaler->GetChildAt(0);
			return Inner->GetChildren() ? Inner->GetChildren()->Num() : 0;
		};
		TestEqual(TEXT("the floating piece shows the progress tooltip"), Pieces(), 1);
		A.Server.Run();
		FloatScene.Paint();
		TestEqual(TEXT("after the series: no tooltip"), Pieces(), 0);
	}
	return true;
}

// The bottom edge: the window taller from its normal height to the bottom of the screen; the pack list takes the room. After-merge
// build 1 (gvbz, 2026-12-01): by the pixel (it was by slot rows), the bottom edge snaps as Config's, and the height is the page's,
// kept under its own id (PersonalUIMenu::BackpackPageId), not the window's; the other sections keep the normal height.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackTallerTest, "ACE.Personal.UI.Backpack.Taller",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackTallerTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("Taller.json"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::Forget(TEXT("Menu1"));
		PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.Options = FPersonalUIDeskOptions();
		const FIntPoint Screen(Css(1600.f, Step), Css(1100.f, Step));
		D.SetScreen(Screen, Step);
		FPersonalUIBackpackSnapshot S = MakeActionInventory();
		PersonalUIBackpack::SetSnapshotForTests(&S);
		FHitScene Scene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
		const FString Id = PersonalUIMenu::OpenNew(0, INDEX_NONE, FString(), TEXT("test"));
		D.MoveTo(Id, FIntPoint(Css(40.f, Step), Css(30.f, Step)));
		Scene.Paint();
		const TSharedRef<SPersonalUIBackpackPage> Page = PersonalUIBackpack::Pages().Last();
		const int32 Row = RowStepPx(Step);
		const int32 Base = D.InsidePx(Id).Y;
		const int32 ListBase = Page->GetScrollBox()->ViewPx();
		const int32 NormalWindowH = D.Rect(Id).Height();
		TestEqual(At + TEXT(": the normal height"), Base, Css(PersonalUIMenu::InsideHeightCss, Step));
		// 2026-11-28 (gvbz): the spacing rule holds at every height: the pack list ends on the bottom line (the page's foot less 16
		// css px), normal and taller.
		auto ListOnLine = [&](const FString& When)
		{
			const FIntRect PageRect = RectOf(Page), List = RectOf(Page->GetScrollBox());
			TestEqual(At + TEXT(": ") + When + TEXT(": the pack list ends on the bottom line"), List.Max.Y, PageRect.Max.Y - Css(16.f, Step));
			AddInfo(FString::Printf(TEXT("%s: %s: the page %d px high, the pack list ends %d px above its foot"), *At, *When, PageRect.Height(), PageRect.Max.Y - List.Max.Y));
		};
		ListOnLine(TEXT("normal"));
		TestEqual(At + TEXT(": no extra room at first"), Page->GetExtraPx(), 0);
		// Locked without Quick-show: no resize; with it, the bottom edge.
		D.Options.bQuickShow = false;
		TestFalse(At + TEXT(": locked, no Ctrl: no resize"), D.BeginDrag(Id, EPersonalUIZone::Bottom));
		D.Options.bQuickShow = true;
		TestTrue(At + TEXT(": Ctrl: the bottom edge resizes"), D.BeginDrag(Id, EPersonalUIZone::Bottom));
		D.DragTo(FIntPoint(0, 2 * Row + Row / 3), false);
		TestEqual(At + TEXT(": a drag of 2.3 rows: exactly that (by the pixel)"), D.InsidePx(Id).Y, Base + 2 * Row + Row / 3);
		D.DragTo(FIntPoint(0, 37), false);
		TestEqual(At + TEXT(": a drag of 37 px: 37 px"), D.InsidePx(Id).Y, Base + 37);
		D.EndDrag();
		Scene.Paint();
		Scene.Paint();
		TestEqual(At + TEXT(": the page has 37 px more"), Page->GetExtraPx(), 37);
		TestEqual(At + TEXT(": the pack list takes the room"), Page->GetScrollBox()->ViewPx(), ListBase + 37);
		ListOnLine(TEXT("37 px taller"));
		// Not shorter than the normal height.
		const int32 Bottom0 = D.Rect(Id).Max.Y;
		D.BeginDrag(Id, EPersonalUIZone::Bottom);
		D.DragTo(FIntPoint(0, -10 * Row), false);
		TestEqual(At + TEXT(": not shorter than normal"), D.InsidePx(Id).Y, Base);
		// Down to the bottom of the screen exactly, no further.
		D.DragTo(FIntPoint(0, 50 * Row), false);
		TestEqual(At + TEXT(": down to the bottom of the screen exactly"), D.Rect(Id).Max.Y, Screen.Y);
		// The bottom edge snaps as Config's: near the screen's bottom it goes onto it; with Shift it does not.
		const int32 Near = Screen.Y - Css(4.f, Step) - Bottom0;
		D.DragTo(FIntPoint(0, Near), false);
		TestEqual(At + TEXT(": 4 css px from the screen's bottom: snapped onto it"), D.Rect(Id).Max.Y, Screen.Y);
		D.DragTo(FIntPoint(0, Near), true);
		TestEqual(At + TEXT(": with Shift: not snapped"), D.Rect(Id).Max.Y, Screen.Y - Css(4.f, Step));
		D.DragTo(FIntPoint(0, 50 * Row), false);
		D.EndDrag();
		const int32 TallPx = D.InsidePx(Id).Y - Base;
		Scene.Paint();
		Scene.Paint();
		ListOnLine(TEXT("to the screen's bottom"));
		// Kept under the page's id (css px), not the window's.
		{
			const FPersonalUIWindowSaved* Kept = D.FindSaved(PersonalUIMenu::BackpackPageId);
			const FPersonalUIWindowSaved* Window = D.FindSaved(Id);
			TestTrue(At + TEXT(": kept under the page's id"), Kept && Kept->bHasSize && FMath::Abs(Css(float(Kept->InsideCss.Y), Step) - (Base + TallPx)) <= 1);
			TestFalse(At + TEXT(": not under the window's id"), Window && Window->bHasSize);
			TestTrue(At + TEXT(": in the windows' file"), D.ToJson()->HasField(PersonalUIMenu::BackpackPageId));
		}
		// A smaller screen: shortened to fit, not reset; the kept height stays and comes back.
		{
			const float KeptCss = PersonalUIMenu::KeptHeightCss(PersonalUIMenu::BackpackPageId);
			const FIntPoint Small(Screen.X, Screen.Y - Css(200.f, Step));
			D.SetScreen(Small, Step);
			TestTrue(At + TEXT(": a smaller screen: shortened to fit"), D.InsidePx(Id).Y > Base && D.InsidePx(Id).Y + (D.Rect(Id).Height() - D.InsidePx(Id).Y) <= Small.Y);
			TestEqual(At + TEXT(": the kept height stays"), PersonalUIMenu::KeptHeightCss(PersonalUIMenu::BackpackPageId), KeptCss);
			D.SetScreen(Screen, Step);
			TestEqual(At + TEXT(": the screen again: the height again"), D.InsidePx(Id).Y, Base + TallPx);
		}
		// Another section: the normal height and no bottom edge; back on Backpack: taller again.
		PersonalUIMenu::Show(Id, PersonalUIMenu::FindSection(TEXT("Community")), INDEX_NONE, TEXT("test"));
		TestEqual(At + TEXT(": another section: the normal height"), D.InsidePx(Id).Y, Base);
		TestTrue(At + TEXT(": another section: no bottom edge"), D.ZoneAt(Id, FIntPoint(D.Rect(Id).Width() / 2, D.Rect(Id).Height() - 2)) == EPersonalUIZone::None);
		PersonalUIMenu::Show(Id, 0, INDEX_NONE, TEXT("test"));
		TestEqual(At + TEXT(": Backpack again: taller again"), D.InsidePx(Id).Y, Base + TallPx);
		Scene.Paint();
		Scene.Paint();
		TestEqual(At + TEXT(": Backpack again: the page has its room again"), PersonalUIBackpack::Pages().Last()->GetExtraPx(), TallPx);
		// Closed and opened on another section: the normal size; then Backpack: its height again. Closed on Backpack and opened again
		// on it: its height.
		PersonalUIMenu::Close(Id, TEXT("test"));
		const FString Again = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Community")), INDEX_NONE, FString(), TEXT("test"));
		TestEqual(At + TEXT(": opened again in the same place"), Again, Id);
		Scene.Paint();
		TestEqual(At + TEXT(": closed, opened on another section: the normal height"), D.InsidePx(Again).Y, Base);
		TestEqual(At + TEXT(": the window drawn at the normal height"), D.Rect(Again).Height(), NormalWindowH);
		PersonalUIMenu::Show(Again, 0, INDEX_NONE, TEXT("test"));
		TestEqual(At + TEXT(": then Backpack: its height"), D.InsidePx(Again).Y, Base + TallPx);
		PersonalUIMenu::Close(Again, TEXT("test"));
		const FString Third = PersonalUIMenu::OpenNew(0, INDEX_NONE, FString(), TEXT("test"));
		TestEqual(At + TEXT(": closed on Backpack, opened on it: its height"), D.InsidePx(Third).Y, Base + TallPx);
		Scene.Paint();
		Scene.Paint();
		TestEqual(At + TEXT(": the page takes the room"), PersonalUIBackpack::Pages().Last()->GetExtraPx(), TallPx);
		// The page's height, whichever window shows it: a second window shows Community, then Backpack moves to it.
		const FString Second = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Community")), INDEX_NONE, Third, TEXT("test"));
		PersonalUIMenu::Show(Third, PersonalUIMenu::FindSection(TEXT("Spells")), INDEX_NONE, TEXT("test"));
		PersonalUIMenu::Show(Second, 0, INDEX_NONE, TEXT("test"));
		TestEqual(At + TEXT(": another window on Backpack: the page's height"), D.InsidePx(Second).Y, Base + TallPx);
		PersonalUIMenu::CloseAll(TEXT("test"));
		D.Options = FPersonalUIDeskOptions();
	}
	PersonalUIWindows::Forget(TEXT("Menu1"));
	PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
	return true;
}
// Pictures (-RenderOffscreen), at every step: selected and protected slots, the drop outline with a dragged item, the menu in its
// forms (Split Stack not available, the open submenu), the gems available and not, the progress tooltip, the taller window; the
// menu rows' text centered on its capitals as stage B checks it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackActionPicturesTest, "ACE.Personal.UI.Backpack.ActionPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackActionPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("ActionPictures.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIControls::SetListInPlaceForTests(true);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetPointerForTests(TOptional<FVector2D>()); };
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	const FString Out = PictureDir() / TEXT("BackpackActions");
	TArray<FString> Summary;
	Summary.Add(TEXT("Picture | step | what was checked"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::Forget(TEXT("Menu1"));
		PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
		D.Options = FPersonalUIDeskOptions();
		const FIntPoint Screen(Css(1200.f, Step), Css(1100.f, Step));
		D.SetScreen(Screen, Step);
		const int32 M = Css(48.f, Step);
		FFakeServer Server;
		Server.S = MakeActionInventory();
		Server.OtherWindow = FIntRect();
		const FPersonalUIBackpackEnv Env = Server.Env();
		PersonalUIBackpack::SetEnvForTests(&Env);
		Server.Show();
		{
			FOpenPacks& Open = OpenPacks();
			Open.SetCharacter(FOpenPacks::Key(Server.S.Server, Server.S.Character));
			for (const FPersonalUIBackpackPack& Pack : Server.S.Packs)
			{
				Open.SetOpen(Pack, Pack.bMain || Pack.Guid == Server.S.Packs[1].Guid);
				Open.SetPackProtected(Pack.Guid, false);
			}
			Open.SetShowProtected(true);
		}
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]]
			+ SOverlay::Slot()[MakeCursorFloat()];
		const FString Id = PersonalUIMenu::OpenNew(0, INDEX_NONE, FString(), TEXT("test"));
		D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(60.f, Step)));
		Render(Root, Screen);
		const TSharedRef<SPersonalUIBackpackPage> Page = PersonalUIBackpack::Pages().Last();
		const int32 PackGuid = Server.S.Packs[1].Guid;
		auto ItemAt = [](int32 Pack, int32 Slot) { const FPersonalUIBackpackPack* P = Current().FindPack(Pack); return P && P->Items.IsValidIndex(Slot) ? P->Items[Slot].Guid : 0; };
		auto Shot = [&](const FString& Name, const FIntRect& Area)
		{
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, *Name), Crop(Picture, Area));
			return Picture;
		};
		auto WindowArea = [&]() { const FIntRect W = D.Rect(Id); return FIntRect(W.Min - FIntPoint(M, M), W.Max + FIntPoint(M, M)); };

		// 1. Selected and protected slots: a Shift range and one with Ctrl; two protected items (one of them selected); Pack protected.
		Selection().Clear();
		ItemClicked(ItemAt(Player, 0), false, false);
		ItemClicked(ItemAt(Player, 2), false, true);
		ItemClicked(ItemAt(PackGuid, 1), true, false);
		OpenPacks().SetItemProtected(ItemAt(Player, 2), true);
		OpenPacks().SetItemProtected(ItemAt(Player, 5), true);
		OpenPacks().SetPackProtected(PackGuid, true);
		Shot(TEXT("Actions_Selected_Protected"), WindowArea());
		TestEqual(At + TEXT(": a selected slot"), Page->GetBlockSlot(Player, 1)->GetOutlineName(), FName(TEXT("slot_selected")));
		TestEqual(At + TEXT(": a selected protected slot shows the selection"), Page->GetBlockSlot(Player, 2)->GetOutlineName(), FName(TEXT("slot_selected")));
		TestTrue(At + TEXT(": a protected slot (the mark)"), Page->GetBlockSlot(Player, 5)->IsMarkShown() && Page->GetBlockSlot(Player, 5)->GetOutlineName().IsNone());
		TestTrue(At + TEXT(": Pack's items protected (the mark)"), Page->GetBlockSlot(PackGuid, 0)->IsMarkShown());
		TestTrue(At + TEXT(": Protect Pack on"), IsPackProtected(PackGuid));
		Summary.Add(FString::Printf(TEXT("Actions_Selected_Protected | %d | 3 selected in a Shift range, 1 with Ctrl, 2 protected (one selected), Pack protected"), Step));

		// 2. A drag: three items, the drop outline on the empty slot under the pointer, the dragged item at the pointer.
		OpenPacks().SetPackProtected(PackGuid, false);
		Selection().Set({ItemAt(Player, 4), ItemAt(Player, 6), ItemAt(Player, 8)});
		Render(Root, Screen);
		const FIntRect Target = RectOf(Page->GetBlockSlot(Player, 45));
		const FVector2D Point = FVector2D(Target.Min + Target.Size() / 2) + FVector2D(Css(6.f, Step), Css(5.f, Step));
		BeginDrag(ItemAt(Player, 4), FVector2D(RectOf(Page->GetBlockSlot(Player, 4)).Min));
		DragTo(Point);
		Shot(TEXT("Actions_Drag"), WindowArea());
		TestEqual(At + TEXT(": the drop outline"), Page->GetBlockSlot(Player, 45)->GetOutlineName(), FName(TEXT("slot_drop")));
		TestEqual(At + TEXT(": three items dragged"), DragCount(), 3);
		CancelDrag();
		Summary.Add(FString::Printf(TEXT("Actions_Drag | %d | 3 items dragged (the first's icon, 3 on it) over an empty slot: slot_drop"), Step));

		// 3 to 5. The menu: one item with others of its kind and Move to Pack open; a stack with Split Stack not available; several items.
		auto MenuShot = [&](const FString& Name, int32 Guid, int32 Slot, bool bOpenSub)
		{
			const FIntRect R = RectOf(Page->GetBlockSlot(Player, Slot));
			Page->OpenMenuFor(Guid, FVector2D(R.Min + FIntPoint(R.Width() / 2, R.Height() / 2)));
			const TSharedPtr<SPersonalUIMenu> Menu = Page->GetMenu();
			if (!TestTrue(At + TEXT(": the menu opens for ") + Name, Menu.IsValid()))
			{
				return TArray<FString>();
			}
			TArray<FString> Rows;
			for (int32 I = 0; I < Menu->GetItems().Num(); ++I)
			{
				Rows.Add(Menu->GetItems()[I].Text + (Menu->GetItems()[I].bEnabled ? TEXT("") : TEXT(" (not available)")));
				if (bOpenSub && Menu->GetItems()[I].Sub.Num())
				{
					Menu->OpenSub(I);
				}
			}
			Shot(Name, WindowArea());
			Page->CloseTip();
			Summary.Add(FString::Printf(TEXT("%s | %d | rows: %s"), *Name, Step, *FString::Join(Rows, TEXT(", "))));
			return Rows;
		};
		Selection().Clear();
		MenuShot(TEXT("Actions_Menu_One"), ItemAt(Player, 4), 4, true);
		Selection().Clear();
		const TArray<FString> StackRows = MenuShot(TEXT("Actions_Menu_Stack"), ItemAt(Player, 2), 2, false);
		// Stage D5: Split Stack is available on a stack.
		TestTrue(At + TEXT(": the stack's menu has Split Stack available"), StackRows.Contains(TEXT("Split Stack")));
		Selection().Set({ItemAt(Player, 9), ItemAt(Player, 10), ItemAt(Player, 5)});
		MenuShot(TEXT("Actions_Menu_Several"), ItemAt(Player, 9), 9, false);
		OpenPacks().SetItemProtected(ItemAt(Player, 2), false);
		OpenPacks().SetItemProtected(ItemAt(Player, 5), false);

		// 6. The gems: not available (no target, no vendor, no player selected), then available.
		Selection().Clear();
		const FIntRect Body = RectOf(PersonalUIMenu::FindWidget(Id)->GetPage());
		const FIntRect GemArea(FIntPoint(Body.Min.X + Css(490.f, Step), Body.Min.Y), FIntPoint(Body.Max.X, Body.Min.Y + Css(275.f, Step)));
		Shot(TEXT("Actions_Gems_NotAvailable"), GemArea);
		for (int32 I = 2; I < 4; ++I)
		{
			TestFalse(At + FString::Printf(TEXT(": large gem %d not available"), I + 1), Page->GetLargeGem(I)->IsEnabled());
		}
		TestFalse(At + TEXT(": Select Target not available"), Page->GetTargetGem()->IsEnabled());
		Server.WorldPlayer = OtherPlayer;
		SelectTarget();
		Server.bVendor = true;
		ItemClicked(ItemAt(Player, 0), false, false);
		Shot(TEXT("Actions_Gems_Available"), GemArea);
		// Autopack (2026-12-08): the pyreal gem (Global Inventory) stays not available; the others are.
		for (int32 I = 0; I < 5; ++I)
		{
			TestEqual(At + FString::Printf(TEXT(": large gem %d available or not"), I + 1), Page->GetLargeGem(I)->IsEnabled(), true);
		}
		TestTrue(At + TEXT(": Select Target available"), Page->GetTargetGem()->IsEnabled());
		TestEqual(At + TEXT(": the target's name"), Page->GetTargetBoxText(), FString(TEXT("Friend")));
		Summary.Add(FString::Printf(TEXT("Actions_Gems | %d | not available: Select Target, Global Inventory, Give Selected, Give All; available with a player selected, the target Friend, a selection and a vendor"), Step));
		Server.bVendor = false;
		Server.WorldPlayer = 0;
		ResetActions();

		// 7. The progress tooltip at the pointer: a series of 23 moves at its 4th.
		{
			TArray<int32> Items;
			for (int32 I = 10; I < 33; ++I)
			{
				Items.Add(ItemAt(Player, I));
			}
			Selection().Set(Items);
			Server.PollsToAnswer = 2;
			PickRow(EMenuRow::MoveToPack, Server.S.Packs[2].Guid);
			for (int32 I = 0; I < 200 && ProgressText() != TEXT("Moving Items: 4 of 23"); ++I)
			{
				Server.Clock += 0.1;
				TickActions();
			}
			TestEqual(At + TEXT(": the progress text"), ProgressText(), FString(TEXT("Moving Items: 4 of 23")));
			const FIntRect W = D.Rect(Id);
			PersonalUIBackpack::SetPointerForTests(FVector2D(W.Min + FIntPoint(Css(300.f, Step), Css(400.f, Step))));
			Shot(TEXT("Actions_Progress"), FIntRect(W.Min + FIntPoint(Css(200.f, Step), Css(330.f, Step)), W.Min + FIntPoint(Css(720.f, Step), Css(480.f, Step))));
			Server.Run(2000);
			ResetActions();
			PersonalUIBackpack::SetPointerForTests(TOptional<FVector2D>());
			Summary.Add(FString::Printf(TEXT("Actions_Progress | %d | Moving Items: 4 of 23 at the pointer"), Step));
		}

		// 8. The taller window: three slot rows more.
		Server.S = MakeActionInventory();
		Server.Show();
		D.Options.bQuickShow = true;
		if (D.BeginDrag(Id, EPersonalUIZone::Bottom))
		{
			D.DragTo(FIntPoint(0, 3 * RowStepPx(Step)), false);
			D.EndDrag();
		}
		D.Options.bQuickShow = false;
		Render(Root, Screen);
		Shot(TEXT("Actions_Taller"), WindowArea());
		TestEqual(At + TEXT(": the taller window: three rows of pixels more"), Page->GetExtraPx(), 3 * RowStepPx(Step));
		Summary.Add(FString::Printf(TEXT("Actions_Taller | %d | 3 slot rows taller: the pack list %d px high"), Step, Page->GetScrollBox()->ViewPx()));

		// The menu rows' text: capitals centered on each row's inside (stage B's check), with HHHH on every row.
		{
			TArray<FPersonalUIMenuItem> Items;
			for (int32 I = 0; I < 5; ++I)
			{
				FPersonalUIMenuItem& Item = Items.AddDefaulted_GetRef();
				Item.Text = TEXT("HHHH");
				Item.bEnabled = I != 2;
			}
			const TSharedRef<SPersonalUIMenu> Menu = SNew(SPersonalUIMenu).Items(Items);
			const FIntPoint MenuSize = Menu->SizePx() + FIntPoint(2 * M, 2 * M);
			const TSharedRef<SWidget> MenuRoot = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().Padding(PersonalUIScale::Units(M))[SNew(SPersonalUIScaler)[Menu]];
			Render(MenuRoot, MenuSize);
			const FPicture P = Render(MenuRoot, MenuSize);
			SavePng(Out / FString::Printf(TEXT("%d/Actions_Menu_Centering.png"), Step), P);
			TArray<FString> Offsets;
			for (int32 I = 0; I < Items.Num(); ++I)
			{
				if (!Items[I].bEnabled)
				{
					continue;
				}
				const FIntRect R = RectOf(Menu->GetRows()[I]);
				const PersonalUIFrame::FSpan Inside = SPersonalUIMenuRow::InsidePx(false, I, Items.Num(), Step);
				const FCaps Caps = MeasureCaps(P, FIntRect(R.Min.X, R.Min.Y, R.Max.X, R.Max.Y));
				if (TestTrue(At + FString::Printf(TEXT(": row %d's capitals found"), I + 1), Caps.bFound))
				{
					const double Off = Caps.Middle() - (R.Min.Y + (Inside.Top + Inside.Bottom) / 2.0);
					Offsets.Add(FString::Printf(TEXT("%+.2f"), Off));
					TestTrue(At + FString::Printf(TEXT(": row %d's capitals centered within 0.6 px (%+.2f)"), I + 1, Off), FMath::Abs(Off) <= 0.6);
				}
			}
			Summary.Add(FString::Printf(TEXT("Menu rows' capitals | %d | off the row's middle: %s px"), Step, *FString::Join(Offsets, TEXT(", "))));
		}
		PersonalUIBackpack::SetEnvForTests(nullptr);
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::Forget(TEXT("Menu1"));
		PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Stage D3 1b: the changes after the report

// Point 2: the retail windows, both ways, on made-up state.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackRetailWindowsTest, "ACE.Personal.UI.Backpack.RetailWindows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackRetailWindowsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("RetailWindows.json"));
	FActionScene A;
	// Retail's windows right of the Backpack window (it ends near x 1000), and a retail window that takes nothing (the chat).
	const TPair<FIntRect, ERetailKind> Windows[] = {
		{FIntRect(1100, 100, 1200, 200), ERetailKind::VendorSell},
		{FIntRect(1200, 100, 1300, 200), ERetailKind::Trade},
		{FIntRect(1300, 100, 1400, 200), ERetailKind::Container},
		{FIntRect(1100, 200, 1200, 300), ERetailKind::Inventory},
		{FIntRect(1200, 200, 1300, 300), ERetailKind::Doll},
		{FIntRect(1300, 200, 1400, 300), ERetailKind::Shortcut},
		{FIntRect(1100, 300, 1400, 400), ERetailKind::None},
	};
	A.Server.RetailRects.Append(Windows, UE_ARRAY_COUNT(Windows));
	const TArray<TPair<FIntRect, ERetailKind>> Copy = A.Server.RetailRects;
	A.EnvCopy = A.Server.Env();
	PersonalUIBackpack::SetEnvForTests(&A.EnvCopy);
	A.Server.Show();
	A.Scene->Paint();
	auto Mid = [](const FIntRect& R) { return R.Min + R.Size() / 2; };
	static const TCHAR* Names[] = {TEXT("none"), TEXT("the sell list"), TEXT("the trade window"), TEXT("the loot and chest window"), TEXT("the retail inventory panel"), TEXT("the doll"), TEXT("the shortcut bar")};

	// The new page to retail: one item goes as retail's own drag would (retail's drop at that point, the whole stack).
	for (const TPair<FIntRect, ERetailKind>& W : Copy)
	{
		if (W.Value == ERetailKind::None)
		{
			continue;
		}
		const int32 Guid = A.ItemAt(Player, 2);
		const int32 Amount = FMath::Max(1, FindItem(Current(), Guid).Item->Count);
		ItemClicked(Guid, false, false);
		A.Drag(Guid, A.CenterOfSlot(Player, 2), Mid(W.Key));
		A.Server.Run();
		FStep Expected = MakeStep(EStepKind::Retail, Guid, 0, 0, 0, Amount);
		Expected.Point = FVector2D(Mid(W.Key));
		TestEqual(FString::Printf(TEXT("one item on %s: retail's drop there"), Names[uint8(W.Value)]), StepsOf(A.Server.Sent), Expected.Describe());
		A.Server.Sent.Reset();
	}
	{
		// On a retail window that takes no item: nothing (and never a drop on the ground).
		ItemClicked(A.ItemAt(Player, 2), false, false);
		A.Drag(A.ItemAt(Player, 2), A.CenterOfSlot(Player, 2), FIntPoint(1250, 350));
		TestEqual(TEXT("one item on a retail window that takes none: nothing"), A.Server.Sent.Num(), 0);
	}
	// A selection of several: the sell list and the trade one at a time (Adding Items), the loot and chest window moved into its
	// container (Moving Items); the shortcut bar, the doll and the retail inventory panel: nothing.
	auto Several = [&]() { Selection().Set({A.ItemAt(Player, 4), A.ItemAt(Player, 5), A.ItemAt(Player, 6)}); return Selection().Get(); };
	for (const TPair<FIntRect, ERetailKind>& W : Copy)
	{
		if (W.Value == ERetailKind::None)
		{
			continue;
		}
		const TArray<int32> Items = Several();
		A.Server.Sent.Reset();
		A.Scene->Paint();
		BeginDrag(Items[0], FVector2D(A.CenterOfSlot(Player, 4)));
		DragTo(FVector2D(Mid(W.Key)));
		DropAt(FVector2D(Mid(W.Key)));
		const FString Progress = ProgressText();
		A.Server.Run();
		const FString Name = FString(TEXT("three items on ")) + Names[uint8(W.Value)];
		switch (W.Value)
		{
		case ERetailKind::VendorSell:
		case ERetailKind::Trade:
			TestEqual(Name + TEXT(": three steps"), A.Server.Sent.Num(), 3);
			TestTrue(Name + TEXT(": added one at a time"), A.Server.Sent.Num() == 3 && A.Server.Sent[0].Kind == (W.Value == ERetailKind::VendorSell ? EStepKind::SellAdd : EStepKind::TradeAdd));
			TestEqual(Name + TEXT(": Adding Items"), Progress, FString(TEXT("Adding Items: 1 of 3")));
			break;
		case ERetailKind::Container:
			TestEqual(Name + TEXT(": three moves into its container"), A.Server.Sent.Num(), 3);
			TestTrue(Name + TEXT(": into the container shown"), A.Server.Sent.Num() == 3 && A.Server.Sent[0].Kind == EStepKind::Move && A.Server.Sent[0].Target == A.Server.LootContainer);
			TestEqual(Name + TEXT(": Moving Items"), Progress, FString(TEXT("Moving Items: 1 of 3")));
			// They come back for the next window.
			A.Server.S = MakeActionInventory();
			A.Server.Show();
			A.Scene->Paint();
			break;
		default:
			TestEqual(Name + TEXT(": nothing"), A.Server.Sent.Num(), 0);
			break;
		}
	}

	// Retail to the new page.
	A.Server.Sent.Reset();
	Selection().Clear();
	const int32 PackGuid = Current().Packs[1].Guid;
	PersonalUIBackpack::SetPackOpen(PackGuid, true);
	A.Scene->Paint();
	const int32 ChestItem = 0x90000001;
	A.Server.Outside.Add(ChestItem);
	FPersonalUIBackpackRetailDrag Drag;
	Drag.Item = ChestItem;
	Drag.Amount = 1;
	{
		// The outline under the pointer while retail's drag is over the page: an empty slot, a block's ground (its pack).
		A.Server.RetailDrag = Drag;
		RetailDragTo(FVector2D(A.CenterOfSlot(PackGuid, 10)));
		A.Scene->Paint();
		TestEqual(TEXT("retail's drag over a slot: the drop outline"), A.Page->GetBlockSlot(PackGuid, 10)->GetOutlineName(), FName(TEXT("slot_drop")));
		const FIntRect Heading = RectOf(A.Page->GetBlockHeading(PackGuid));
		RetailDragTo(FVector2D(Heading.Min + FIntPoint(Heading.Width() / 2, Heading.Height() / 2)));
		A.Scene->Paint();
		TestTrue(TEXT("retail's drag over a block's ground: that pack takes it (its place in the column outlined)"),
			RetailDragTarget().Kind == EDropKind::Pack && RetailDragTarget().Pack == PackGuid && A.Page->GetPackSlot(1)->GetOutlineName() == FName(TEXT("slot_drop")));
		RetailDragTo(FVector2D(1500, 900));
		A.Scene->Paint();
		TestTrue(TEXT("off the page: no outline"), RetailDragTarget().Kind == EDropKind::None && A.Page->GetBlockSlot(PackGuid, 10)->GetOutlineName().IsNone());
	}
	{
		// Let go over a page slot: the new interface takes the release (retail never drops it), and the item moves there.
		A.Server.RetailDrag = Drag;
		TestTrue(TEXT("a chest item let go over a pack slot: taken"), HandleRetailRelease(FVector2D(A.CenterOfSlot(PackGuid, 10))));
		TestEqual(TEXT("retail's drag ended"), A.Server.RetailCancels, 1);
		A.Server.Run();
		TestEqual(TEXT("a chest item into Pack at that slot (its end)"), StepsOf(A.Server.Sent), MakeStep(EStepKind::Move, ChestItem, PackGuid, 5).Describe());
		TestEqual(TEXT("it is in Pack now"), FindItem(Current(), ChestItem).Pack, PackGuid);
		A.Server.Sent.Reset();
	}
	{
		// Onto a pack in the column, onto an equipment place it can be worn at, onto the model.
		const int32 Second = 0x90000002, Helm = 0x8000100A;
		A.Server.Outside.Add(Second);
		Drag.Item = Second;
		A.Server.RetailDrag = Drag;
		HandleRetailRelease(FVector2D(A.CenterOf(A.Page->GetPackSlot(2))));
		A.Server.Run();
		TestTrue(TEXT("a chest item onto a pack in the column: into it"), A.Server.Sent.Num() == 1 && A.Server.Sent[0].Target == Current().Packs[2].Guid);
		A.Server.Sent.Reset();
		// The helm through the retail panel (the character's own): as a page drag would go.
		Drag.Item = Helm;
		A.Server.RetailDrag = Drag;
		HandleRetailRelease(FVector2D(A.CenterOf(A.Page->GetPlace(PersonalUIBackpack::FindPlace(TEXT("Head"))))));
		A.Server.Run();
		TestEqual(TEXT("an own item from the retail panel onto its place: worn"), StepsOf(A.Server.Sent), MakeStep(EStepKind::Wield, Helm, 0, 0, ACEEquipMask::HeadWear).Describe());
		A.Server.Sent.Reset();
	}
	{
		// From the sell list: taken out of the list; from the shortcut bar: the shortcut removed; from another list: nothing.
		FPersonalUIBackpackRetailDrag Sell;
		Sell.Item = A.ItemAt(Player, 3);
		Sell.bFromSellList = true;
		A.Server.RetailDrag = Sell;
		TestTrue(TEXT("from the sell list onto the page: taken"), HandleRetailRelease(FVector2D(A.CenterOfSlot(Player, 50))));
		TestEqual(TEXT("from the sell list: out of the list"), A.Server.SellListRemoved, TArray<int32>({Sell.Item}));
		TestEqual(TEXT("from the sell list: the item does not move"), A.Server.Sent.Num(), 0);
		FPersonalUIBackpackRetailDrag Shortcut;
		Shortcut.Item = A.ItemAt(Player, 3);
		Shortcut.ShortcutSlot = 4;
		A.Server.RetailDrag = Shortcut;
		TestTrue(TEXT("from the shortcut bar onto the page: taken"), HandleRetailRelease(FVector2D(A.CenterOfSlot(Player, 50))));
		TestEqual(TEXT("from the shortcut bar: the shortcut removed"), A.Server.ShortcutsRemoved, TArray<int32>({4}));
		FPersonalUIBackpackRetailDrag Salvage;
		Salvage.Item = A.ItemAt(Player, 3);
		Salvage.bOtherList = true;
		A.Server.RetailDrag = Salvage;
		TestTrue(TEXT("from the salvage list onto the page: taken (never dropped)"), HandleRetailRelease(FVector2D(A.CenterOfSlot(Player, 50))));
		TestEqual(TEXT("from the salvage list: nothing"), A.Server.Sent.Num(), 0);
	}
	{
		// Never a drop on the ground: over the page's ground, over another new window, the release is taken and nothing happens.
		Drag.Item = 0x90000003;
		A.Server.Outside.Add(Drag.Item);
		A.Server.RetailDrag = Drag;
		const FIntRect Model = RectOf(A.Page->GetRatingsHeading());
		TestTrue(TEXT("over the page where nothing takes it: taken"), HandleRetailRelease(FVector2D(Model.Min + FIntPoint(5, 30))));
		TestEqual(TEXT("over the page where nothing takes it: nothing"), A.Server.Sent.Num(), 0);
		A.Server.RetailDrag = Drag;
		TestTrue(TEXT("over another new window: taken"), HandleRetailRelease(FVector2D(A.Server.NewWindow.Min + FIntPoint(5, 5))));
		TestEqual(TEXT("over another new window: nothing"), A.Server.Sent.Num(), 0);
		// A retail window under the page: the page is drawn over it, so the page takes the release (and the page's own drops).
		A.Server.RetailRects.Add({RectOf(A.Page->GetScrollBox()), ERetailKind::Inventory});
		A.Server.RetailDrag = Drag;
		TestTrue(TEXT("a retail window under the page: the page takes retail's release"), HandleRetailRelease(FVector2D(A.CenterOfSlot(Player, 60))));
		A.Server.Run();
		TestTrue(TEXT("a retail window under the page: the item goes into the page's pack"), A.Server.Sent.Num() == 1 && A.Server.Sent[0].Target == Player);
		A.Server.Sent.Reset();
		ItemClicked(A.ItemAt(Player, 0), false, false);
		TestTrue(TEXT("a retail window under the page: the page's drag targets the page"), TargetAt(FVector2D(A.CenterOfSlot(Player, 60))).Kind == EDropKind::PackSlot);
		A.Server.RetailRects.Pop();
		// Over a retail window or the world: retail's own release.
		A.Server.RetailDrag = Drag;
		TestFalse(TEXT("over a retail window: retail's"), HandleRetailRelease(FVector2D(1150, 150)));
		TestFalse(TEXT("over the world: retail's"), HandleRetailRelease(FVector2D(1500, 900)));
		A.Server.RetailDrag = FPersonalUIBackpackRetailDrag();
		TestFalse(TEXT("no retail drag: nothing taken"), HandleRetailRelease(FVector2D(A.CenterOfSlot(Player, 50))));
	}
	return true;
}

// Points 3 to 5: Give Selected without worn items; the hourglass and progress tooltip for at least 0.3 s; an empty place clears.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackChangesTest, "ACE.Personal.UI.Backpack.Changes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackChangesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("Changes.json"));
	FActionScene A;
	// Point 3.
	{
		A.Server.WorldPlayer = OtherPlayer;
		SelectTarget();
		const TSharedPtr<SPersonalUIGem> GiveSel = A.Page->GetLargeGem(2);
		Selection().Set({int32(0x80003001)});
		A.Scene->Paint();
		TestFalse(TEXT("only a worn item selected: Give Selected not available"), GiveSel->IsEnabled());
		Selection().Set({A.ItemAt(Player, 0), int32(0x80003001), A.ItemAt(Player, 1)});
		A.Scene->Paint();
		TestTrue(TEXT("packed and worn items selected: Give Selected available"), GiveSel->IsEnabled());
		const int32 First = A.ItemAt(Player, 0), Second = A.ItemAt(Player, 1);
		GiveSel->Click();
		A.Server.Run();
		TestEqual(TEXT("Give Selected: the packed items only"), StepsOf(A.Server.Sent),
			MakeStep(EStepKind::Give, First, OtherPlayer).Describe() + TEXT("; ") + MakeStep(EStepKind::Give, Second, OtherPlayer).Describe());
		TestTrue(TEXT("the worn item is still worn"), FindItem(Current(), 0x80003001).IsWorn());
		A.Server.Sent.Reset();
		ResetActions();
		A.Server.S = MakeActionInventory();
		A.Server.Show();
		A.Scene->Paint();
	}
	// Point 4: a series of three answered at once keeps the hourglass and its last text 0.3 s; one item shows neither.
	{
		A.Server.PollsToAnswer = 1;
		A.Server.BusyCursorChanges = 0;
		const double Start = A.Server.Clock;
		Selection().Set({A.ItemAt(Player, 0), A.ItemAt(Player, 1), A.ItemAt(Player, 4)});
		PickRow(EMenuRow::MoveToPack, Current().Packs[1].Guid);
		for (int32 I = 0; I < 5; ++I)
		{
			A.Server.Clock += 0.01;
			TickActions();
		}
		TestFalse(TEXT("three moves answered at once: the series is done"), IsBusy());
		TestEqual(TEXT("three moves: all sent"), A.Server.Sent.Num(), 3);
		TestTrue(TEXT("before 0.3 s: the hourglass still on"), A.Server.bBusyCursor);
		TestEqual(TEXT("before 0.3 s: the last text stays"), ProgressText(), FString(TEXT("Moving Items: 3 of 3")));
		A.Server.Clock = Start + 0.29;
		TickActions();
		TestTrue(TEXT("at 0.29 s: still on"), A.Server.bBusyCursor && !ProgressText().IsEmpty());
		A.Server.Clock = Start + 0.31;
		TickActions();
		TestFalse(TEXT("after 0.3 s: the hourglass off"), A.Server.bBusyCursor);
		TestTrue(TEXT("after 0.3 s: no text"), ProgressText().IsEmpty());
		TestEqual(TEXT("the hourglass on once and off once"), A.Server.BusyCursorChanges, 2);
		A.Server.BusyCursorChanges = 0;
		Selection().Set({A.ItemAt(Player, 0)});
		PickRow(EMenuRow::MoveToPack, Current().Packs[2].Guid);
		for (int32 I = 0; I < 5; ++I)
		{
			A.Server.Clock += 0.01;
			TickActions();
			TestTrue(TEXT("one item: no text"), ProgressText().IsEmpty());
		}
		TestEqual(TEXT("one item: no hourglass"), A.Server.BusyCursorChanges, 0);
		A.Server.Sent.Reset();
	}
	// Point 5: a click on an empty equipment place clears the selection.
	{
		ItemClicked(A.ItemAt(Player, 2), false, false);
		A.Scene->Paint();
		TestEqual(TEXT("one item selected"), Selection().Num(), 1);
		A.Scene->Click(A.CenterOf(A.Page->GetPlace(PersonalUIBackpack::FindPlace(TEXT("Head")))));
		TestTrue(TEXT("a click on an empty place clears the selection"), Selection().IsEmpty());
		ItemClicked(A.ItemAt(Player, 2), false, false);
		A.Scene->Click(A.CenterOf(A.Page->GetPlace(PersonalUIBackpack::FindPlace(TEXT("Chest")))));
		TestEqual(TEXT("a click on a worn item selects it"), Selection().Get(), TArray<int32>({int32(0x80003001)}));
	}
	return true;
}

// Point 6 (-RenderOffscreen): the one-line tooltip at every percent from 80 to 120 (plan 48 fixes), for texts ending in s, 3, y, W, f and starting with W and J:
// no ink outside the plate's inside, the same room left and right within a pixel. The widths other pieces size from text.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITooltipWidthTest, "ACE.Personal.UI.TooltipWidth",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITooltipWidthTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("TooltipWidth.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FString Out = PictureDir() / TEXT("Tooltips");
	const TCHAR* Texts[] = {TEXT("12 Healing Potions"), TEXT("Moving Items: 4 of 23"), TEXT("Lucky Gold Key"), TEXT("Rune of W"), TEXT("Leaf of the Elf"),
		TEXT("Wand of Warding"), TEXT("Jade Amulet"), TEXT("Pathwarden Token"), TEXT("Giving Items: 23 of 23")};
	TArray<FString> Summary;
	Summary.Add(TEXT("text | step | plate px | text box: palette (CSS) px, drawn px | ink room left, right (px) inside the plate's inside"));
	int32 Even = 0, Measured = 0;
	for (int32 Step = PersonalUISizes::MinStep; Step <= PersonalUISizes::MaxStep; ++Step)
	{
		PersonalUIScale::SetTestStep(Step);
		const int32 M = Css(20.f, Step);
		const int32 Border = Css(2.f, Step);
		for (const TCHAR* Text : Texts)
		{
			const TSharedRef<SPersonalUITooltip> Tip = SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Text));
			const TSharedRef<SWidget> Root = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(PersonalUIScale::Units(M))[SNew(SPersonalUIScaler)[Tip]];
			const FIntPoint Size(Css(420.f, Step), Css(70.f, Step));
			Render(Root, Size);
			const FPicture P = Render(Root, Size);
			const FIntRect Plate = RectOf(Tip);
			// The plate's inside: inside its 2 css px bevel. Ink: pixels much lighter than the plate's ground.
			const FIntRect Inside(Plate.Min + FIntPoint(Border, Border), Plate.Max - FIntPoint(Border, Border));
			const FIntRect Search(Plate.Min - FIntPoint(Css(10.f, Step), 0), Plate.Max + FIntPoint(Css(10.f, Step), 0));
			const float GroundLuma = P.Luma(Inside.Min.X + 1, Inside.Max.Y - 2);
			int32 InkMin = MAX_int32, InkMax = MIN_int32;
			for (int32 Y = Inside.Min.Y; Y < Inside.Max.Y; ++Y)
			{
				for (int32 X = Search.Min.X; X < Search.Max.X; ++X)
				{
					if (P.Luma(X, Y) > GroundLuma + 70.f && (X < Inside.Min.X + 1 || X >= Inside.Max.X - 1 ? P.Luma(X, Y) > 200.f : true))
					{
						InkMin = FMath::Min(InkMin, X);
						InkMax = FMath::Max(InkMax, X);
					}
				}
			}
			const int32 Left = InkMin - Inside.Min.X, Right = Inside.Max.X - 1 - InkMax;
			const FString What = FString::Printf(TEXT("%d%% '%s'"), Step, Text);
			TestTrue(What + TEXT(": ink found"), InkMin <= InkMax);
			TestTrue(What + FString::Printf(TEXT(": no ink outside the plate's inside (room %d, %d)"), Left, Right), Left >= 1 && Right >= 1);
			TestTrue(What + FString::Printf(TEXT(": the same room left and right within a pixel (%d, %d)"), Left, Right), FMath::Abs(Left - Right) <= 1);
			++Measured;
			Even += Left == Right ? 1 : 0;
			const FSlateFontInfo Font = PersonalUIFonts::Font(PersonalUIFonts::Small());
			Summary.Add(FString::Printf(TEXT("%s | %d | %d | %d, %d | %d, %d"), Text, Step, Plate.Width(), PersonalUIText::CssWidthPx(Text, Font, Step),
				PersonalUIText::DrawnWidthPx(Text, Font, Step), Left, Right));
			if (FCString::Strcmp(Text, TEXT("12 Healing Potions")) == 0 || FCString::Strcmp(Text, TEXT("Moving Items: 4 of 23")) == 0)
			{
				SavePng(Out / FString::Printf(TEXT("%d/Tooltip_%s.png"), Step, FCString::Strcmp(Text, TEXT("12 Healing Potions")) == 0 ? TEXT("Item") : TEXT("Progress")),
					Crop(P, FIntRect(Plate.Min - FIntPoint(M / 2, M / 2), Plate.Max + FIntPoint(M / 2, M / 2))));
			}
		}
		// The other pieces that size from a measured text: the palette's width against the drawn one, in pixels (reported).
		const TPair<const TCHAR*, PersonalUIFonts::FSpec> Pieces[] = {
			{TEXT("menu row (body 15)"), PersonalUIFonts::Body()}, {TEXT("tab, heading (section)"), PersonalUIFonts::Section()},
			{TEXT("tooltip title"), PersonalUIFonts::TipTitle()}};
		for (const TPair<const TCHAR*, PersonalUIFonts::FSpec>& Piece : Pieces)
		{
			int32 Worst = 0;
			FString WorstText;
			for (const TCHAR* Text : Texts)
			{
				const FSlateFontInfo Font = PersonalUIFonts::Font(Piece.Value);
				const int32 D = PersonalUIText::DrawnWidthPx(Text, Font, Step) - PersonalUIText::CssWidthPx(Text, Font, Step);
				if (D > Worst)
				{
					Worst = D;
					WorstText = Text;
				}
			}
			Summary.Add(FString::Printf(TEXT("%s | %d | drawn wider than the palette by at most %d px ('%s')"), Piece.Key, Step, Worst, *WorstText));
		}
	}
	// Laid out with the same room on both sides; on the picture a letter's faintest column can fall on either side of what counts as ink.
	TestTrue(FString::Printf(TEXT("the same room left and right to the pixel on %d of %d tooltips (at least 85%%)"), Even, Measured), Even * 100 >= Measured * 85);
	AddInfo(FString::Printf(TEXT("Tooltips with the same room left and right to the pixel: %d of %d"), Even, Measured));
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}
// ---------------------------------------------------------------------------------------------------------------------------
// Stage D4: pack windows, pack names, moving a pack's contents.

namespace PersonalUIBackpackTests
{
	FPersonalUIBackpackItem Salvage(int32 Guid, int32 Material, int32 WeenieClass, int32 Units)
	{
		FPersonalUIBackpackItem Out = Item(Guid, TEXT("Salvage"));
		Out.ItemType = 0x40000000;
		Out.MaterialType = Material;
		Out.WeenieClass = WeenieClass;
		Out.Structure = Units;
		Out.MaxStructure = 100;
		return Out;
	}

	/** A pack window of the made-up inventory, at a place, painted. */
	TSharedPtr<SPersonalUIPackWindow> OpenPackWindow(FActionScene& A, int32 Pack, FIntPoint At)
	{
		if (!PersonalUIPackWindows::Open(Pack))
		{
			return nullptr;
		}
		PersonalUIWindows::Desk().MoveTo(PersonalUIPackWindows::IdFor(Pack), At);
		A.Scene->Paint();
		A.Scene->Paint();
		return PersonalUIPackWindows::Find(Pack);
	}

	FIntPoint MidOf(const FIntRect& R)
	{
		return R.Min + R.Size() / 2;
	}

	FIntPoint CenterOfWindowSlot(FActionScene& A, const TSharedPtr<SPersonalUIPackWindow>& W, int32 Slot)
	{
		return A.CenterOf(W ? W->GetSlot(Slot) : nullptr);
	}
}

// Select All on salvage: full bags of a material whatever the weenie class, partial bags of that material; other materials and
// things that are not salvage keep the weenie class rule; the row shows only with another item to select.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowSalvageTest, "ACE.Personal.UI.PackWindow.Salvage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowSalvageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("Salvage.json"));
	FPersonalUIBackpackSnapshot S = MakeInventory(2);
	// Steel (64): the class salvaging makes (20993) and the ...100 class (29581); full (100 units) and partial bags. Iron (21).
	FPersonalUIBackpackPack& Pack = S.Packs[1];
	Pack.Items.Reset();
	Pack.Items.Add(Salvage(0x80009001, 64, 20993, 100));
	Pack.Items.Add(Salvage(0x80009002, 64, 29581, 100));
	Pack.Items.Add(Salvage(0x80009003, 64, 20993, 47));
	Pack.Items.Add(Salvage(0x80009004, 64, 20993, 12));
	Pack.Items.Add(Salvage(0x80009005, 21, 20983, 100));
	Pack.Items.Add(Salvage(0x80009006, 21, 20983, 30));
	S.Packs[2].Items.Reset();
	S.Packs[2].Items.Add(Salvage(0x80009007, 64, 29581, 100));
	PersonalUIBackpack::SetSnapshotForTests(&S);
	auto Sorted = [](TArray<int32> A) { A.Sort(); return Ids(A); };
	TestTrue(TEXT("a bag of 100 units is full"), IsFullSalvage(Pack.Items[0]));
	TestFalse(TEXT("a bag of 47 units is partial"), IsFullSalvage(Pack.Items[2]));
	TestEqual(TEXT("a full steel bag: every full steel bag, both classes, in every pack"), Sorted(SameKind(S, 0x80009001)), Sorted({int32(0x80009001), int32(0x80009002), int32(0x80009007)}));
	TestEqual(TEXT("a full steel bag of the second class: the same"), Sorted(SameKind(S, 0x80009002)), Sorted({int32(0x80009001), int32(0x80009002), int32(0x80009007)}));
	TestEqual(TEXT("a partial steel bag: the partial steel bags"), Sorted(SameKind(S, 0x80009003)), Sorted({int32(0x80009003), int32(0x80009004)}));
	TestEqual(TEXT("a full iron bag: only itself (the partial iron bag is not full)"), Sorted(SameKind(S, 0x80009005)), Sorted({int32(0x80009005)}));
	auto HasSelectAll = [&](int32 Guid)
	{
		return MenuRows(S, OpenPacks(), {Guid}).ContainsByPredicate([](const FMenuRowSpec& Row) { return Row.Row == EMenuRow::SelectAll; });
	};
	TestTrue(TEXT("Select All on a full steel bag"), HasSelectAll(0x80009001));
	TestFalse(TEXT("no Select All on the only full iron bag"), HasSelectAll(0x80009005));
	TestFalse(TEXT("no Select All on the only partial iron bag"), HasSelectAll(0x80009006));
	// Not salvage: the weenie class, as built in stage D3.
	FPersonalUIBackpackSnapshot T = MakeActionInventory();
	const int32 Potion = T.Packs[0].Items[2].Guid;
	TArray<int32> Want;
	for (const FPersonalUIBackpackItem& It : T.Packs[0].Items)
	{
		if (It.WeenieClass == 377)
		{
			Want.Add(It.Guid);
		}
	}
	TestEqual(TEXT("a potion (not salvage): the same weenie class"), Sorted(SameKind(T, Potion)), Sorted(Want));
	// An item of TinkeringMaterial with no material (not a bag of salvage): by its weenie class.
	FPersonalUIBackpackItem Odd = Item(0x80009100, TEXT("Odd"));
	Odd.ItemType = 0x40000000;
	Odd.WeenieClass = 5;
	TestFalse(TEXT("no material: not salvage"), IsSalvage(Odd));
	return true;
}

// The window's size by whole slots: the references' sizes, the three limits, the scrollbar's room, every edge and corner.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowStepsTest, "ACE.Personal.UI.PackWindow.Steps",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowStepsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIPackWindows;
	FFixture Fixture(TEXT("Steps.json"));
	// pack_rects.json at 100%: the ground of 8 by 3 is 350 by 168, 12 by 2 is 518 by 126, 4 by 4 with the scrollbar 200 by 210.
	TestEqual(TEXT("8 by 3 of 24 slots"), StepsInsidePx(100, FIntPoint(8, 3), 24), FIntPoint(350, 168));
	TestEqual(TEXT("12 by 2 of 24 slots"), StepsInsidePx(100, FIntPoint(12, 2), 24), FIntPoint(518, 126));
	TestEqual(TEXT("4 by 4 of 24 slots: the scrollbar 4 css px right of the slots"), StepsInsidePx(100, FIntPoint(4, 4), 24), FIntPoint(200, 210));
	TestEqual(TEXT("the frame: the thin-line and the black outside it"), FramePx(100), 2);
	TestEqual(TEXT("the first time: 8 across, the rows the pack needs"), DefaultSteps(24), FIntPoint(8, 3));
	// 2026-11-30: as many rows as the pack needs (no cap of 12; the main backpack's own window is fixed at 8 by 13, MainPack).
	TestEqual(TEXT("the first time, 102 slots: 8 across, the 13 rows they need"), DefaultSteps(102), FIntPoint(8, 13));
	const FIntPoint Big(100000, 100000);
	// Stage D5 1b: 2 to 17 across and rows, at least 16 showing.
	TestEqual(TEXT("as large as asked: 17 across, no more rows than 24 slots need there"), InsideToSteps(100, Big, Big, 24), FIntPoint(17, 2));
	TestEqual(TEXT("the main backpack: 17 by 6 at most (102 slots)"), InsideToSteps(100, Big, Big, 102), FIntPoint(17, 6));
	TestEqual(TEXT("a 300-slot pack: 17 by 17 at most"), InsideToSteps(100, Big, Big, 300), FIntPoint(17, 17));
	TestEqual(TEXT("as small as asked: 2 by 8 (16 showing)"), InsideToSteps(100, FIntPoint(1, 1), Big, 24), FIntPoint(2, 8));
	TestEqual(TEXT("8 across and 10 rows asked: 3, all the pack needs"), InsideToSteps(100, StepsInsidePx(100, FIntPoint(8, 10), 24), Big, 24), FIntPoint(8, 3));
	TestEqual(TEXT("the narrow reference back to its steps"), InsideToSteps(100, FIntPoint(200, 210), Big, 24), FIntPoint(4, 4));
	TestEqual(TEXT("a screen that holds 5 rows"), InsideToSteps(100, Big, StepsInsidePx(100, FIntPoint(12, 5), 300) + FIntPoint(20, 20), 300).Y, 5);
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		for (const FIntPoint Steps : {FIntPoint(2, 8), FIntPoint(8, 2), FIntPoint(8, 3), FIntPoint(12, 2), FIntPoint(4, 4), FIntPoint(5, 5), FIntPoint(17, 2)})
		{
			TestEqual(FString::Printf(TEXT("%d%%: %dx%d to pixels and back"), Step, Steps.X, Steps.Y), InsideToSteps(Step, StepsInsidePx(Step, Steps, 24), Big, 24), Steps);
		}
	}

	// On the desk: every edge and corner by whole slots (Quick-show held), the slots reflowing, the rows scrolling.
	FActionScene A;
	const int32 Sack = Current().Packs[1].Guid;
	// Room on every side for the corners (the screen stops a drag).
	const TSharedPtr<SPersonalUIPackWindow> W = OpenPackWindow(A, Sack, FIntPoint(500, 250));
	if (!TestTrue(TEXT("the window opened"), W.IsValid()))
	{
		return true;
	}
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FString Id = IdFor(Sack);
	TestEqual(TEXT("opened at 8 by 3 (24 slots)"), W->GetLayout(), FIntPoint(8, 3));
	TestEqual(TEXT("the window: the ground and the frame"), D.Rect(Id).Size(), FIntPoint(354, 172));
	TestFalse(TEXT("UI locked, no Quick-show: no resizing"), D.BeginDrag(Id, EPersonalUIZone::Right));
	D.Options.bQuickShow = true;
	struct FCase
	{
		EPersonalUIZone Zone;
		FIntPoint Delta;
		FIntPoint Want;
	};
	const FCase Cases[] = {
		// Stage D5 1b: at 4 across at least 4 rows (16 showing).
		{EPersonalUIZone::Right, FIntPoint(4 * 42, 0), FIntPoint(12, 2)},
		{EPersonalUIZone::Left, FIntPoint(8 * 42, 0), FIntPoint(4, 4)},
		{EPersonalUIZone::Bottom, FIntPoint(0, 10 * 42), FIntPoint(4, 6)},
		{EPersonalUIZone::Top, FIntPoint(0, 3 * 42), FIntPoint(4, 4)},
		{EPersonalUIZone::TopLeft, FIntPoint(-2 * 42, -42), FIntPoint(6, 4)},
		{EPersonalUIZone::TopRight, FIntPoint(42, 42), FIntPoint(7, 3)},
		{EPersonalUIZone::BottomLeft, FIntPoint(-42, 2 * 42), FIntPoint(8, 3)},
		{EPersonalUIZone::BottomRight, FIntPoint(-4 * 42, -2 * 42), FIntPoint(4, 4)},
	};
	for (const FCase& C : Cases)
	{
		if (TestTrue(FString::Printf(TEXT("%d: a resize starts"), int32(C.Zone)), D.BeginDrag(Id, C.Zone)))
		{
			D.DragTo(C.Delta, false);
			D.EndDrag();
		}
		A.Scene->Paint();
		TestEqual(FString::Printf(TEXT("zone %d: by whole slots (%d x %d, at %d,%d)"), int32(C.Zone), W->GetLayout().X, W->GetLayout().Y, D.Rect(Id).Min.X, D.Rect(Id).Min.Y), W->GetLayout(), C.Want);
		const bool bScroll = C.Want.Y < RowsNeeded(24, C.Want.X);
		TestEqual(FString::Printf(TEXT("zone %d: the scrollbar while rows do not fit"), int32(C.Zone)), W->IsScrolling(), bScroll);
		TestEqual(FString::Printf(TEXT("zone %d: the window's size"), int32(C.Zone)), D.Rect(Id).Size(), StepsInsidePx(100, C.Want, 24) + FIntPoint(4, 4));
	}
	// The slots reflow: at 4 across the fifth item is on the second row (the last case left it at 4 by 4).
	A.Scene->Paint();
	TestEqual(TEXT("4 by 4"), W->GetLayout(), FIntPoint(4, 4));
	const FIntRect First = RectOf(W->GetSlot(0)), Fifth = RectOf(W->GetSlot(4));
	TestTrue(TEXT("reflow: slot 5 is under slot 1"), Fifth.Min.X == First.Min.X && Fifth.Min.Y == First.Min.Y + 42);
	// The wheel scrolls the rows that do not fit.
	TestTrue(TEXT("scrolls (24 slots, 4 rows of 4)"), W->IsScrolling() && W->GetScrollBox()->IsNeeded());
	TestTrue(TEXT("the wheel over the slots is the window's"), A.Scene->IsOverWheel(A.CenterOf(W->GetSlot(0))));
	W->GetScrollBox()->SetOffsetPx(84.f);
	A.Scene->Paint();
	TestEqual(TEXT("scrolled two rows"), RectOf(W->GetSlot(8)).Min.Y, First.Min.Y);
	D.Options.bQuickShow = false;
	return true;
}

// The Pack Window gem as a toggle; several windows; every item action from a window; one selection across the page and the
// windows; Shift inside a window and not across; pin and Quick-show; the state per character and the windows back after a login;
// a pack that leaves the character; Escape's order.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowWindowsTest, "ACE.Personal.UI.PackWindow.Windows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowWindowsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("Windows.json"));
	FActionScene A;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const int32 Sack = Current().Packs[1].Guid, Pack2 = Current().Packs[2].Guid;
	SetPackOpen(Sack, true);
	A.Scene->Paint();

	// The gem: a toggle, drawn on while the window is open.
	const TSharedPtr<SPersonalUIGem> Gem = A.Page->GetBlockHeading(Sack)->GetGems()[1];
	TestEqual(TEXT("the fourth gem is Pack Window"), A.Page->TipFor(Gem), FString(TEXT("Pack Window")));
	A.Scene->Paint();
	TestTrue(TEXT("Pack Window is available"), Gem->IsEnabled());
	A.Scene->Click(A.CenterOf(Gem));
	TestTrue(TEXT("a press on the gem opens the pack's window"), PersonalUIPackWindows::IsOpen(Sack));
	A.Scene->Paint();
	TestTrue(TEXT("the gem is drawn on while the window is open"), Gem->IsOn() && Gem->GetBodyName().ToString().Contains(TEXT("on")));
	A.Scene->Click(A.CenterOf(Gem));
	TestFalse(TEXT("a press on the gem again closes it"), PersonalUIPackWindows::IsOpen(Sack));
	A.Scene->Paint();
	TestFalse(TEXT("the gem is drawn off"), Gem->IsOn());
	TestFalse(TEXT("closed by the gem: not kept open"), OpenPacks().IsPackWindowOpen(Sack));

	// Two windows (and the main backpack's): each its own, several at once.
	const TSharedPtr<SPersonalUIPackWindow> W1 = OpenPackWindow(A, Sack, FIntPoint(1050, 450));
	const TSharedPtr<SPersonalUIPackWindow> W2 = OpenPackWindow(A, Pack2, FIntPoint(1050, 700));
	if (!TestTrue(TEXT("two windows"), W1.IsValid() && W2.IsValid()))
	{
		return true;
	}
	TestEqual(TEXT("the head shows the pack's name"), W1->GetName(), FString(TEXT("Pack")));
	TestTrue(TEXT("the main backpack has one too"), PersonalUIPackWindows::Open(Player));
	TestEqual(TEXT("three windows open"), PersonalUIPackWindows::Windows().Num(), 3);
	PersonalUIPackWindows::Close(Player, TEXT("close"));
	A.Scene->Paint();
	TestEqual(TEXT("the slots: every slot of the pack"), W1->NumSlots(), 24);

	// Selecting in a window: a click, Ctrl, Shift inside the window; a Shift range does not cross into another window.
	const int32 S0 = A.ItemAt(Sack, 0), S1 = A.ItemAt(Sack, 1), S3 = A.ItemAt(Sack, 3), P0 = A.ItemAt(Pack2, 0), P2 = A.ItemAt(Pack2, 2);
	A.Scene->Click(CenterOfWindowSlot(A, W1, 0));
	TestEqual(TEXT("a click in a window: the item alone"), Selection().Get(), TArray<int32>({S0}));
	TestEqual(TEXT("the window's slot shows the selection"), W1->GetSlot(0)->GetOutlineName(), FName(TEXT("slot_selected")));
	W1->PressItemForTests(S3, false, true);
	TestEqual(TEXT("Shift in the window: the range along its slots"), Selection().Num(), 4);
	W2->PressItemForTests(P2, false, true);
	TestEqual(TEXT("Shift in another window: a plain click there (no range across windows)"), Selection().Get(), TArray<int32>({P2}));
	W2->PressItemForTests(P0, true, false);
	TestEqual(TEXT("Ctrl in a window adds"), Selection().Num(), 2);
	// One selection: a Ctrl click on the page adds to it.
	ItemClicked(A.ItemAt(Player, 0), true, false);
	TestEqual(TEXT("one selection across the page and the windows"), Selection().Num(), 3);
	A.Scene->Paint();
	TestEqual(TEXT("the page draws the same selection"), A.Page->GetBlockSlot(Player, 0)->GetOutlineName(), FName(TEXT("slot_selected")));
	TestEqual(TEXT("the second window draws it"), W2->GetSlot(0)->GetOutlineName(), FName(TEXT("slot_selected")));
	// A Shift range on the page runs along the page's blocks, not into the windows.
	ItemClicked(A.ItemAt(Player, 2), false, false);
	ItemClicked(A.ItemAt(Sack, 1), false, true);
	TestTrue(TEXT("Shift on the page: along the page's blocks (the main backpack and Pack)"), Selection().Num() == 36 + 2);
	// Protected items: the orange outline in the window too.
	EmptyClicked();
	OpenPacks().SetItemProtected(S1, true);
	A.Scene->Paint();
	TestTrue(TEXT("a protected item in a window: the protection mark"), W1->GetSlot(1)->IsMarkShown() && W1->GetSlot(1)->GetOutlineName().IsNone());
	OpenPacks().SetItemProtected(S1, false);
	// A double click uses the item.
	{
		const TSharedPtr<SPersonalUIItemSlot> Slot = W1->GetSlot(0);
		A.Scene->Paint();
		const FGeometry G = Slot->GetPaintSpaceGeometry();
		Slot->OnMouseButtonDoubleClick(G, FHitScene::Event(A.CenterOf(Slot), EKeys::LeftMouseButton));
		TestEqual(TEXT("a double click in a window uses the item"), A.Server.Used.Num() ? A.Server.Used.Last() : 0, S0);
	}
	// The menu: the same rows as on the page.
	A.Scene->Click(CenterOfWindowSlot(A, W1, 0), EKeys::RightMouseButton);
	{
		const TSharedPtr<SPersonalUIMenu> Menu = W1->GetHost()->GetMenu();
		if (TestTrue(TEXT("a right click in a window opens the menu"), Menu.IsValid()))
		{
			TArray<FString> Rows;
			for (const FPersonalUIMenuItem& It : Menu->GetItems())
			{
				Rows.Add(It.Text);
			}
			TestEqual(TEXT("the full menu (a stack of a kind)"), FString::Join(Rows, TEXT(", ")), FString(TEXT("Examine, Select All, Split Stack, Move to Pack, Protect Items")));
			Menu->Pick(0);
			TestEqual(TEXT("Examine from a window"), A.Server.Examined.Num() ? A.Server.Examined.Last() : 0, S0);
		}
	}
	// Drops: between windows, from a window to the page and back, to the world, to a retail window.
	A.Server.RetailRects.Add({FIntRect(1450, 100, 1550, 200), ERetailKind::Container});
	A.EnvCopy = A.Server.Env();
	SetEnvForTests(&A.EnvCopy);
	A.Server.Show();
	A.Scene->Paint();
	auto DragOne = [&](int32 Guid, FIntPoint From, FIntPoint To)
	{
		EmptyClicked();
		ItemClicked(Guid, false, false);
		A.Server.Sent.Reset();
		A.Drag(Guid, From, To);
		A.Server.Run();
		return StepsOf(A.Server.Sent);
	};
	{
		const int32 Item = A.ItemAt(Sack, 1);
		BeginDrag(Item, FVector2D(CenterOfWindowSlot(A, W1, 1)));
		DragTo(FVector2D(CenterOfWindowSlot(A, W2, 10)));
		A.Scene->Paint();
		TestEqual(TEXT("the drop outline on the other window's slot"), W2->GetSlot(10)->GetOutlineName(), FName(TEXT("slot_drop")));
		TestTrue(TEXT("no tooltip while dragging"), W1->GetHost()->GetOpenTipText().IsEmpty());
		CancelDrag();
		const FString Want = MakeStep(EStepKind::Move, Item, Pack2, FMath::Min(10, Current().FindPack(Pack2)->Items.Num())).Describe();
		TestEqual(TEXT("a window to another window's slot"), DragOne(Item, CenterOfWindowSlot(A, W1, 1), CenterOfWindowSlot(A, W2, 10)), Want);
	}
	{
		const int32 Item = A.ItemAt(Sack, 0);
		TestEqual(TEXT("a window to the page"), DragOne(Item, CenterOfWindowSlot(A, W1, 0), A.CenterOfSlot(Player, 40)),
			MakeStep(EStepKind::Move, Item, Player, 38).Describe());
		const int32 Back = A.ItemAt(Player, 38);
		const FString Want = MakeStep(EStepKind::Move, Back, Sack, Current().FindPack(Sack)->Items.Num()).Describe();
		TestEqual(TEXT("the page to a window"), DragOne(Back, A.CenterOfSlot(Player, 38), CenterOfWindowSlot(A, W1, 20)), Want);
	}
	{
		const int32 Item = A.ItemAt(Sack, 0);
		FStep World = MakeStep(EStepKind::World, Item, 0, 0, 0, FMath::Max(1, FindItem(Current(), Item).Item->Count));
		World.Point = FVector2D(1300, 960);
		TestEqual(TEXT("a window to the world: retail's world drop"), DragOne(Item, CenterOfWindowSlot(A, W1, 0), FIntPoint(1300, 960)), World.Describe());
		const int32 Next = A.ItemAt(Sack, 0);
		FStep Retail = MakeStep(EStepKind::Retail, Next, 0, 0, 0, FMath::Max(1, FindItem(Current(), Next).Item->Count));
		Retail.Point = FVector2D(1500, 150);
		TestEqual(TEXT("a window to a retail window: retail's drop there"), DragOne(Next, CenterOfWindowSlot(A, W1, 0), FIntPoint(1500, 150)), Retail.Describe());
	}

	// 2026-11-30 (gvbz, audit): a pack window has no Pin: it cannot be pinned and its head always shows (before: pinned, only the slots).
	const FString Id1 = PersonalUIPackWindows::IdFor(Sack);
	const FIntRect Before = RectOf(W1->GetSlot(0));
	PersonalUIWindows::SetPinned(Id1, true);
	A.Scene->Paint();
	TestFalse(TEXT("no Pin: it cannot be pinned"), D.IsPinned(Id1));
	TestTrue(TEXT("no Pin: the head (the name, Close) always shows"), D.IsChromeShown(Id1) && W1->GetNameBox()->GetVisibility().IsVisible() && W1->GetCloseButton()->GetVisibility().IsVisible());
	TestEqual(TEXT("no Pin: the slots in the same place"), RectOf(W1->GetSlot(0)), Before);
	{
		FDropTarget Out;
		TestTrue(TEXT("the head row is the window's"), W1->TargetAt(FVector2D(D.Rect(Id1).Min + FIntPoint(20, 12)), Out));
		TestTrue(TEXT("the slots are"), W1->TargetAt(FVector2D(A.CenterOf(W1->GetSlot(0))), Out) && Out.Kind == EDropKind::PackSlot);
	}

	// Escape: the selection first; Escape never closes a pack window (2026-11-30; before: the front pack window that was not pinned).
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	TickActions();
	PersonalUIWindows::Raise(PersonalUIPackWindows::IdFor(Pack2));
	ItemClicked(A.ItemAt(Pack2, 0), false, false);
	TestTrue(TEXT("Escape: taken"), FPersonalNewInterface::HandleEscape(false));
	TestTrue(TEXT("Escape: the selection first"), Selection().IsEmpty() && PersonalUIPackWindows::IsOpen(Pack2));
	FPersonalNewInterface::HandleEscape(false);
	FPersonalNewInterface::HandleEscape(false);
	TestTrue(TEXT("Escape again, and again: no pack window closes"), PersonalUIPackWindows::IsOpen(Pack2) && PersonalUIPackWindows::IsOpen(Sack));
	// Its Close closes it for the character.
	PersonalUIPackWindows::Close(Pack2, TEXT("close"));
	TestFalse(TEXT("closed by Close"), PersonalUIPackWindows::IsOpen(Pack2));
	TestFalse(TEXT("closed by Close: not kept open"), OpenPacks().IsPackWindowOpen(Pack2));

	// Kept per server and character: a login comes back to the same windows, places and sizes; another character has none.
	const FIntRect Place = D.Rect(Id1);
	TestTrue(TEXT("kept open for the character"), OpenPacks().IsPackWindowOpen(Sack));
	PersonalUIPackWindows::HideAll();
	TestFalse(TEXT("logged out: the window goes"), PersonalUIPackWindows::IsOpen(Sack));
	TestTrue(TEXT("still kept for the next login"), OpenPacks().IsPackWindowOpen(Sack));
	{
		// Read from the file again, as at the next start.
		FOpenPacks Fresh;
		Fresh.Load(PersonalUIBackpack::SavePath());
		Fresh.SetCharacter(FOpenPacks::Key(Current().Server, Current().Character));
		TestTrue(TEXT("the file keeps the window"), Fresh.IsPackWindowOpen(Sack));
		Fresh.SetCharacter(FOpenPacks::Key(Current().Server, TEXT("Someone Else")));
		TestEqual(TEXT("another character has no pack windows"), Fresh.PackWindows().Num(), 0);
		Fresh.SetCharacter(FOpenPacks::Key(TEXT("Another Server"), Current().Character));
		TestEqual(TEXT("the same name on another server has none"), Fresh.PackWindows().Num(), 0);
	}
	PersonalUIPackWindows::Tick();
	A.Scene->Paint();
	TestTrue(TEXT("after the login the window is back"), PersonalUIPackWindows::IsOpen(Sack));
	TestEqual(TEXT("in the same place and size"), D.Rect(Id1), Place);
	TestFalse(TEXT("not pinned"), D.IsPinned(Id1));

	// A pack that leaves the character: its window closes, and once the inventory has settled it is no longer kept.
	FPersonalUIBackpackSnapshot Gone = A.Server.S;
	Gone.Packs.RemoveAll([Sack](const FPersonalUIBackpackPack& P) { return P.Guid == Sack; });
	A.Server.S = Gone;
	A.Server.Show();
	PersonalUIPackWindows::Tick();
	TestFalse(TEXT("the pack left: its window closed"), PersonalUIPackWindows::IsOpen(Sack));
	TestTrue(TEXT("dropped from the saved state once the inventory settled"), OpenPacks().DropMissingPackState(Current()) && !OpenPacks().IsPackWindowOpen(Sack));
	return true;
}

// Rename Pack (stage D4 1b): from a right click on the pack's name, in its heading on the page or its window's head; none on the
// packs column or the rest of a heading or head; the field in each place; a closed block stays closed (renamed from the window);
// Enter, Escape, a click elsewhere, an empty name, 24 characters, the main backpack; the name in the heading, the window, the
// column's tooltip and Move to Pack, and in the file.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowRenameTest, "ACE.Personal.UI.PackWindow.Rename",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowRenameTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("Rename.json"));
	FActionScene A;
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	const int32 Sack = Current().Packs[1].Guid;
	const TSharedPtr<SPersonalUIPackWindow> W = OpenPackWindow(A, Sack, FIntPoint(1050, 450));
	if (!TestTrue(TEXT("the Sack's window"), W.IsValid()))
	{
		return true;
	}
	// After-merge build 1 (gvbz, 2026-12-01): a pack in the column opens its one row, Protect Pack (Unprotect Pack once protected); no rename.
	for (const TCHAR* Expected : {TEXT("Protect Pack"), TEXT("Unprotect Pack")})
	{
		A.Scene->Click(A.CenterOf(A.Page->GetPackSlot(1)), EKeys::RightMouseButton);
		const TSharedPtr<SPersonalUIMenu> PackMenu = A.Page->GetMenu();
		TestTrue(FString::Printf(TEXT("a right click on a pack in the column: Examine, %s"), Expected), PackMenu.IsValid() && PackMenu->GetItems().Num() == 2
			&& PackMenu->GetItems()[0].Text == TEXT("Examine") && PackMenu->GetItems()[1].Text == Expected);
		TestFalse(TEXT("and no rename"), PersonalUIPackNames::IsRenaming());
		if (PackMenu)
		{
			PackMenu->Pick(1);
		}
	}
	TestFalse(TEXT("picked twice: the pack as before (not protected)"), IsPackProtected(Sack));

	// The heading's name on the page.
	SetPackOpen(Sack, true);
	A.Scene->Paint();
	TSharedPtr<SPersonalUIHeading> Heading = A.Page->GetBlockHeading(Sack);
	if (!TestTrue(TEXT("the Sack's heading"), Heading.IsValid()))
	{
		return true;
	}
	{
		const FIntRect H = RectOf(Heading);
		A.Scene->Click(FIntPoint(H.Min.X + 300, H.Min.Y + H.Height() / 2), EKeys::RightMouseButton);
		TestFalse(TEXT("a right click on the heading's line: no menu"), A.Page->GetMenu().IsValid());
	}
	A.Scene->Click(A.CenterOf(Heading->GetName()), EKeys::RightMouseButton);
	TSharedPtr<SPersonalUIMenu> Menu = A.Page->GetMenu();
	if (!TestTrue(TEXT("a right click on the heading's name opens the menu"), Menu.IsValid()) || !TestEqual(TEXT("one row"), Menu->GetItems().Num(), 1))
	{
		return true;
	}
	TestEqual(TEXT("Rename Pack"), Menu->GetItems()[0].Text, FString(TEXT("Rename Pack")));
	Menu->Pick(0);
	A.Scene->Paint();
	TestTrue(TEXT("renaming in the heading"), PersonalUIPackNames::IsRenamingIn(Sack, false));
	Heading = A.Page->GetBlockHeading(Sack);
	TestTrue(TEXT("the heading holds the field"), Heading->GetName() && Heading->GetName()->GetType() == FName(TEXT("SRenameField")));
	TestFalse(TEXT("the window's head does not"), W->IsFieldShown());
	TestTrue(TEXT("the field has the name"), PersonalUIPackNames::GetEditable().IsValid() && PersonalUIPackNames::GetEditable()->GetText().ToString() == TEXT("Pack"));
	PersonalUIPackNames::Commit(TEXT("Loot"));
	A.Scene->Paint();
	TestFalse(TEXT("Enter: the field goes"), PersonalUIPackNames::IsRenaming());
	TestEqual(TEXT("the heading"), A.Page->GetBlockName(Sack), FString(TEXT("Loot")));
	TestEqual(TEXT("at once in the window's head"), W->GetName(), FString(TEXT("Loot")));
	TestEqual(TEXT("the column's tooltip"), A.Page->TipFor(A.Page->GetPackSlot(1)), FString::Printf(TEXT("Loot (%d/24 items)"), Current().Packs[1].Items.Num()));
	{
		const TArray<FMenuRowSpec> Rows = MenuRows(Current(), OpenPacks(), {A.ItemAt(Player, 0)});
		const FMenuRowSpec* Move = Rows.FindByPredicate([](const FMenuRowSpec& Row) { return Row.Row == EMenuRow::MoveToPack; });
		TestTrue(TEXT("Move to Pack lists it by its name"), Move && Move->Packs.ContainsByPredicate([Sack](const TPair<int32, FString>& P) { return P.Key == Sack && P.Value == TEXT("Loot"); }));
	}
	TestEqual(TEXT("kept in the file"), [&] { FOpenPacks F; F.Load(SavePath()); F.SetCharacter(FOpenPacks::Key(Current().Server, Current().Character)); return F.PackName(Sack); }(), FString(TEXT("Loot")));

	// The window's name, with the pack's block closed: the block stays closed.
	SetPackOpen(Sack, false);
	A.Scene->Paint();
	{
		const FIntRect Name = RectOf(W->GetNameBox());
		A.Scene->Click(FIntPoint(Name.Min.X - 4, Name.Min.Y + Name.Height() / 2), EKeys::RightMouseButton);
		TestFalse(TEXT("a right click on the head beside the name: no menu"), W->GetHost()->GetMenu().IsValid());
	}
	A.Scene->Click(A.CenterOf(W->GetNameClick()), EKeys::RightMouseButton);
	Menu = W->GetHost()->GetMenu();
	if (TestTrue(TEXT("a right click on the window's name opens the menu"), Menu.IsValid()) && TestEqual(TEXT("one row there too"), Menu->GetItems().Num(), 1))
	{
		TestEqual(TEXT("Rename Pack in the window"), Menu->GetItems()[0].Text, FString(TEXT("Rename Pack")));
		Menu->Pick(0);
	}
	A.Scene->Paint();
	A.Scene->Paint();
	TestTrue(TEXT("renaming in the window's head"), PersonalUIPackNames::IsRenamingIn(Sack, true) && W->IsFieldShown());
	TestFalse(TEXT("nothing opened the closed block"), A.Page->GetBlocks().Contains(Sack));
	{
		const FIntRect Head = RectOf(W->GetHead()), Field = RectOf(W->GetNameBox()), Close = RectOf(W->GetCloseButton());
		TestEqual(TEXT("the field is as high as the head"), Field.Height(), Head.Height());
		TestTrue(FString::Printf(TEXT("the field: at most 162 css px, not past Close (%d wide, ends %d, Close at %d)"), Field.Width(), Field.Max.X, Close.Min.X), Field.Width() <= 162 && Field.Max.X <= Close.Min.X);
		TestTrue(TEXT("the field has the name"), PersonalUIPackNames::GetEditable().IsValid() && PersonalUIPackNames::GetEditable()->GetText().ToString() == TEXT("Loot"));
	}
	PersonalUIPackNames::Commit(TEXT("Spare"));
	A.Scene->Paint();
	TestFalse(TEXT("Enter in the window: the field goes"), W->IsFieldShown());
	TestEqual(TEXT("the window's head"), W->GetName(), FString(TEXT("Spare")));
	TestTrue(TEXT("the column's tooltip at once"), A.Page->TipFor(A.Page->GetPackSlot(1)).StartsWith(TEXT("Spare (")));
	SetPackOpen(Sack, true);
	A.Scene->Paint();
	TestEqual(TEXT("the heading when the block opens"), A.Page->GetBlockName(Sack), FString(TEXT("Spare")));

	// Escape keeps the old name.
	PersonalUIPackNames::BeginRename(Sack, false);
	A.Scene->Paint();
	TestTrue(TEXT("Escape: taken"), FPersonalNewInterface::HandleEscape(false));
	TestFalse(TEXT("Escape ends the rename"), PersonalUIPackNames::IsRenaming());
	TestEqual(TEXT("Escape: the old name"), Current().FindPack(Sack)->Name, FString(TEXT("Spare")));
	TestTrue(TEXT("Escape did not close the window"), PersonalUIMenu::IsOpen(A.Id) && PersonalUIPackWindows::IsOpen(Sack));
	// A click elsewhere keeps the old name (in the window too).
	PersonalUIPackNames::BeginRename(Sack, true);
	A.Scene->Paint();
	PersonalUIControls::HandlePressAt(FVector2D(A.CenterOfSlot(Player, 60)));
	TestFalse(TEXT("a click elsewhere ends the rename"), PersonalUIPackNames::IsRenaming());
	TestEqual(TEXT("a click elsewhere: the old name"), Current().FindPack(Sack)->Name, FString(TEXT("Spare")));
	// 24 characters at most.
	PersonalUIPackNames::BeginRename(Sack, false);
	PersonalUIPackNames::Commit(TEXT("A Very Long Name For A Small Sack"));
	TestEqual(TEXT("24 characters at most"), Current().FindPack(Sack)->Name.Len(), 24);
	// An empty name: the default again.
	PersonalUIPackNames::BeginRename(Sack, true);
	PersonalUIPackNames::Commit(TEXT("   "));
	A.Scene->Paint();
	TestEqual(TEXT("an empty name: the server's name again"), Current().FindPack(Sack)->Name, FString(TEXT("Pack")));
	TestEqual(TEXT("the heading too"), A.Page->GetBlockName(Sack), FString(TEXT("Pack")));
	TestEqual(TEXT("the window too"), W->GetName(), FString(TEXT("Pack")));
	// The main backpack, from its heading's name.
	A.Scene->Click(A.CenterOf(A.Page->GetBlockHeading(Player)->GetName()), EKeys::RightMouseButton);
	if (const TSharedPtr<SPersonalUIMenu> MainMenu = A.Page->GetMenu())
	{
		MainMenu->Pick(0);
	}
	TestTrue(TEXT("the main backpack can be renamed"), PersonalUIPackNames::IsRenamingIn(Player, false));
	PersonalUIPackNames::Commit(TEXT("Everyday"));
	A.Scene->Paint();
	TestEqual(TEXT("the main backpack's heading"), A.Page->GetBlockName(Player), FString(TEXT("Everyday")));
	TestEqual(TEXT("a named main backpack's tooltip: its name in place of Main Pack"), A.Page->TipFor(A.Page->GetPackSlot(0)), FString(TEXT("Everyday")));
	PersonalUIPackNames::BeginRename(Player, false);
	PersonalUIPackNames::Commit(FString());
	A.Scene->Paint();
	TestEqual(TEXT("cleared: Backpack"), A.Page->GetBlockName(Player), FString(TEXT("Backpack")));
	TestEqual(TEXT("cleared: Main Pack"), A.Page->TipFor(A.Page->GetPackSlot(0)), FString(TEXT("Main Pack")));
	return true;
}

// Moving a pack's contents: all fit, some fit, protected items, a protected pack, an empty pack, onto itself, the main backpack,
// onto the loot and chest window, the queue's texts, Escape; a click on a pack still opens its block.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowPackDropTest, "ACE.Personal.UI.PackWindow.PackDrop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowPackDropTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("PackDrop.json"));
	// The rules alone.
	{
		FPersonalUIBackpackSnapshot S = MakeInventory(3);
		FOpenPacks State;
		State.SetCharacter(FOpenPacks::Key(S.Server, S.Character));
		FItemFacts Facts;
		const int32 From = S.Packs[1].Guid, To = S.Packs[2].Guid, Empty = S.Packs[3].Guid;
		S.Packs[3].Items.Reset();
		FDropTarget Slot;
		Slot.Kind = EDropKind::PackSlot;
		Slot.Pack = To;
		Slot.Slot = 0;
		const int32 Already = S.Packs[2].Items.Num();
		FPackDropPlan Plan = PlanPackDrop(S, State, From, Slot, Facts);
		TestEqual(TEXT("all fit: its 5 items"), Plan.Plan.Steps.Num(), 5);
		TestTrue(TEXT("its contents, in their order, from that slot on"), Plan.Kind == EPackDrop::Contents && Plan.Plan.Steps[0].Item == S.Packs[1].Items[0].Guid
			&& Plan.Plan.Steps[0].Placement == 0 && Plan.Plan.Steps[4].Placement == 4 && Plan.Plan.Steps[4].Target == To);
		TestTrue(TEXT("never joining a stack: moves only"), !Plan.Plan.Steps.ContainsByPredicate([](const FStep& St) { return St.Kind != EStepKind::Move; }));
		// Some fit: the target with 2 free slots.
		S.Packs[2].Slots = Already + 2;
		Plan = PlanPackDrop(S, State, From, Slot, Facts);
		TestEqual(TEXT("some fit: as many as there are free slots"), Plan.Plan.Steps.Num(), 2);
		S.Packs[2].Slots = 24;
		// Protected items stay; a protected pack moves nothing.
		State.SetItemProtected(S.Packs[1].Items[1].Guid, true);
		Plan = PlanPackDrop(S, State, From, Slot, Facts);
		TestTrue(TEXT("a protected item stays"), Plan.Plan.Steps.Num() == 4 && !Plan.Plan.Steps.ContainsByPredicate([&](const FStep& St) { return St.Item == S.Packs[1].Items[1].Guid; }));
		State.SetPackProtected(From, true);
		TestEqual(TEXT("Protect Pack on: nothing moves"), PlanPackDrop(S, State, From, Slot, Facts).Kind, EPackDrop::None);
		State.SetPackProtected(From, false);
		State.SetItemProtected(S.Packs[1].Items[1].Guid, false);
		// Onto its own slots: nothing. The main backpack is not dragged.
		FDropTarget Own = Slot;
		Own.Pack = From;
		TestEqual(TEXT("onto its own slots: nothing"), PlanPackDrop(S, State, From, Own, Facts).Kind, EPackDrop::None);
		TestEqual(TEXT("the main backpack: nothing"), PlanPackDrop(S, State, S.Packs[0].Guid, Slot, Facts).Kind, EPackDrop::None);
		FDropTarget PackTarget;
		PackTarget.Kind = EDropKind::Pack;
		PackTarget.Pack = To;
		TestEqual(TEXT("onto a pack of the column: nothing (only an item slot)"), PlanPackDrop(S, State, From, PackTarget, Facts).Kind, EPackDrop::None);
		// An empty pack moves itself where the container takes packs (the server: the character or house storage).
		FDropTarget Chest;
		Chest.Kind = EDropKind::Retail;
		Chest.RetailKind = ERetailKind::Container;
		Chest.Container = 0x70001000;
		Facts.HasRoom = [](int32, int32 Container) { return Container == 0x70001000; };
		Plan = PlanPackDrop(S, State, Empty, Chest, Facts);
		TestTrue(TEXT("an empty pack onto storage: the pack itself"), Plan.Kind == EPackDrop::Pack && Plan.Plan.Steps.Num() == 1 && Plan.Plan.Steps[0].Item == Empty && Plan.Plan.Steps[0].bOutside);
		TestEqual(TEXT("an empty pack onto another side pack: no room for a pack"), PlanPackDrop(S, State, Empty, Slot, Facts).Kind, EPackDrop::NoRoomForPack);
		FDropTarget Main = Slot;
		Main.Pack = S.Packs[0].Guid;
		TestEqual(TEXT("an empty pack onto the main backpack: nothing (it is there)"), PlanPackDrop(S, State, Empty, Main, Facts).Kind, EPackDrop::None);
		// Its contents onto the loot and chest window: each into the container, the longer time limit.
		Plan = PlanPackDrop(S, State, From, Chest, Facts);
		TestTrue(TEXT("onto a chest: every item moved in, marked as outside"), Plan.Plan.Steps.Num() == 5 && Plan.Plan.Steps[0].Target == 0x70001000 && Plan.Plan.Steps[0].bOutside);
	}

	// On the page: a pack dragged from the column onto a pack window's slot; the queue's texts; Escape.
	FActionScene A;
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	const int32 Sack = Current().Packs[1].Guid, Pack2 = Current().Packs[2].Guid;
	const TSharedPtr<SPersonalUIPackWindow> W2 = OpenPackWindow(A, Pack2, FIntPoint(1050, 450));
	if (!TestTrue(TEXT("a pack window"), W2.IsValid()))
	{
		return true;
	}
	// A click on a pack still opens its block.
	A.Scene->Click(A.CenterOf(A.Page->GetPackSlot(1)));
	TestTrue(TEXT("a click on a pack opens its block"), A.Page->GetBlocks().Contains(Sack));
	const TArray<int32> Moving = [&] { TArray<int32> Out; for (const FPersonalUIBackpackItem& It : Current().FindPack(Sack)->Items) Out.Add(It.Guid); return Out; }();
	const int32 InPack2 = Current().FindPack(Pack2)->Items.Num();
	TestFalse(TEXT("the main backpack cannot be dragged"), BeginPackDrag(Player, FVector2D(A.CenterOf(A.Page->GetPackSlot(0)))));
	TestTrue(TEXT("a side pack can"), BeginPackDrag(Sack, FVector2D(A.CenterOf(A.Page->GetPackSlot(1)))));
	DragTo(FVector2D(CenterOfWindowSlot(A, W2, 15)));
	A.Scene->Paint();
	TestEqual(TEXT("the drop outline on the window's slot"), W2->GetSlot(15)->GetOutlineName(), FName(TEXT("slot_drop")));
	DragTo(FVector2D(A.CenterOfSlot(Sack, 2)));
	A.Scene->Paint();
	TestTrue(TEXT("no outline on its own slots"), A.Page->GetBlockSlot(Sack, 2)->GetOutlineName() != FName(TEXT("slot_drop")));
	DropAt(FVector2D(A.CenterOfSlot(Sack, 2)));
	TestFalse(TEXT("onto its own slots: nothing"), IsBusy());
	BeginPackDrag(Sack, FVector2D(A.CenterOf(A.Page->GetPackSlot(1))));
	DropAt(FVector2D(CenterOfWindowSlot(A, W2, 15)));
	TestTrue(TEXT("a series runs"), IsBusy());
	TestEqual(TEXT("its text"), ProgressText(), FString::Printf(TEXT("Moving Items: 1 of %d"), Moving.Num()));
	TestTrue(TEXT("no question asked"), A.Server.Asked.Num() == 0);
	A.Server.Run();
	TestEqual(TEXT("the Sack is empty"), Current().FindPack(Sack)->Items.Num(), 0);
	TestEqual(TEXT("everything is in Pack 2"), Current().FindPack(Pack2)->Items.Num(), InPack2 + Moving.Num());
	TestTrue(TEXT("in their order, after Pack 2's own"), Current().FindPack(Pack2)->Items.Num() > InPack2 && Current().FindPack(Pack2)->Items[InPack2].Guid == Moving[0]);
	TestTrue(TEXT("the pack stays where it is"), Current().PackIndex(Sack) == 1);
	// Escape stops it after the step in progress.
	{
		const TSharedPtr<SPersonalUIPackWindow> W1 = OpenPackWindow(A, Sack, FIntPoint(1050, 700));
		BeginPackDrag(Pack2, FVector2D(A.CenterOf(A.Page->GetPackSlot(2))));
		DropAt(FVector2D(CenterOfWindowSlot(A, W1, 0)));
		TestTrue(TEXT("back: a series runs"), IsBusy());
		TickActions();
		TestTrue(TEXT("Escape: taken"), FPersonalNewInterface::HandleEscape(false));
		A.Server.Run();
		TestTrue(TEXT("Escape stopped it: only the first item moved"), Current().FindPack(Sack)->Items.Num() == 1);
	}
	return true;
}

// Pictures (-RenderOffscreen): the five pack window references and Heading_Rename with pack_rects.json at every step (strict at
// 100%); the Pack Window gem drawn on; a window with selected and protected items and the drop outline; the dragged item during
// a retail drag over a window; the name's capitals centered as stage B measures them.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowPicturesTest, "ACE.Personal.UI.PackWindow.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("PackPictures.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetPointerForTests(TOptional<FVector2D>()); };
	// 2026-11-29: the references are drawn at 100% Pack Window Opacity with Umber (the stone ground).
	using EOpacity = PersonalUIInterfaceLook::EOpacity;
	const int32 OldOpacity = PersonalUIInterfaceLook::GetOpacity(EOpacity::PackWindow), OldBackground = PersonalUIInterfaceLook::GetBackground();
	PersonalUIInterfaceLook::SetOpacity(EOpacity::PackWindow, 100);
	PersonalUIInterfaceLook::SetBackground(0);
	ON_SCOPE_EXIT { PersonalUIInterfaceLook::SetOpacity(EOpacity::PackWindow, OldOpacity); PersonalUIInterfaceLook::SetBackground(OldBackground); };
	const FString Out = PictureDir() / TEXT("PackWindow");
	TSharedPtr<FJsonObject> Rects;
	{
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/pack_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/pack_rects.json) are not on this computer: pictures only."));
			Rects.Reset();
		}
	}
	TArray<FString> Summary;
	Summary.Add(TEXT("Picture | step | worst rect (px, piece) | pixels outside item icons, the name and the scrollbar's handle: mean, share > 24 | sizes"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();

	// The made-up inventory: Pack, Salvage and Pack 3 with 24 slots and 14 items each, as the references.
	FPersonalUIBackpackSnapshot S = MakeInventory(3);
	const TCHAR* Names[] = {TEXT("Pack"), TEXT("Salvage"), TEXT("Pack 3")};
	for (int32 P = 1; P <= 3; ++P)
	{
		FPersonalUIBackpackPack& Pack = S.Packs[P];
		Pack.Name = Names[P - 1];
		Pack.Items.Reset();
		for (int32 I = 0; I < 14; ++I)
		{
			Pack.Items.Add(Item(0x80004000 + P * 100 + I, TEXT("Gem"), I == 3 ? 100 : 0));
		}
	}

	struct FShot
	{
		const TCHAR* Name;
		int32 PackIndex;
		FIntPoint Steps;
		bool bPinned;
		bool bQuickShow;
	};
	const FShot Shots[] = {
		{TEXT("PackWindow_Default"), 1, FIntPoint(8, 3), false, false},
		{TEXT("PackWindow_Wide"), 2, FIntPoint(12, 2), false, false},
		{TEXT("PackWindow_Narrow"), 3, FIntPoint(4, 4), false, false},
		// 2026-11-30 (gvbz, audit): PackWindow_Pinned and PackWindow_PinnedQuickshow are not compared any more (a pack window has no Pin).
	};

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1200.f, Step), Css(1000.f, Step));
		const int32 M = Css(48.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]]
			+ SOverlay::Slot()[MakeCursorFloat()];
		PersonalUIBackpack::SetSnapshotForTests(&S);
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		const bool bRef = Rects && Rects->TryGetObjectField(FString::FromInt(Step), StepObject);

		for (const FShot& Shot : Shots)
		{
			PersonalUIPackWindows::HideAll();
			D.Options = FPersonalUIDeskOptions();
			D.SetScreen(Screen, Step);
			const int32 Pack = S.Packs[Shot.PackIndex].Guid;
			const FString Id = PersonalUIPackWindows::IdFor(Pack);
			// Its size by slots, kept for the character as a resize leaves it.
			FPersonalUIWindowSaved Saved;
			Saved.bHasSize = true;
			Saved.Steps = Shot.Steps;
			OpenPacks().SetPackWindowState(Pack, Saved);
			PersonalUIPackWindows::Open(Pack, EPersonalUIPressLook::Ready);
			const int32 F = PersonalUIPackWindows::FramePx(Step);
			D.MoveTo(Id, FIntPoint(M - F, M - F));
			PersonalUIWindows::SetPinned(Id, Shot.bPinned);
			D.Options.bQuickShow = Shot.bQuickShow;
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Pack);
			if (!TestTrue(At + TEXT(": the window opened"), W.IsValid()))
			{
				continue;
			}
			// Plan 48: the thin border's rounded corners, at the made steps.
			if (FCString::Strcmp(Shot.Name, TEXT("PackWindow_Default")) == 0 && (Step == 80 || Step == 100 || Step == 120))
			{
				TArray<FString> Lines;
				const bool bCorners = PersonalUICornerCheck::AllCorners(Picture, D.Rect(Id), Lines);
				for (const FString& Line : Lines)
				{
					AddInfo(At + TEXT(": pack window corner ") + Line);
				}
				TestTrue(At + TEXT(": the pack window's four corners are the plan's 2 px rounding"), bCorners);
			}
			const FIntRect Ground(D.Rect(Id).Min + FIntPoint(F, F), D.Rect(Id).Max - FIntPoint(F, F));
			const FIntRect Canvas(Ground.Min - FIntPoint(M, M), Ground.Max + FIntPoint(M, M));
			const FPicture Client = Crop(Picture, Canvas);
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Shot.Name);
			SavePng(Base + TEXT(".png"), Client);
			TestEqual(At + TEXT(": ") + Shot.Name + TEXT(" by slots"), W->GetLayout(), Shot.Steps);
			auto Local = [&Canvas](const FIntRect& R) { return FIntRect(R.Min - Canvas.Min, R.Max - Canvas.Min); };
			TArray<TPair<FString, FIntRect>> Pieces;
			Pieces.Add({TEXT("window"), Local(Ground)});
			Pieces.Add({TEXT("head"), Local(RectOf(W->GetHead()))});
			Pieces.Add({TEXT("name"), Local(RectOf(W->GetNameBox()))});
			Pieces.Add({TEXT("close"), Local(RectOf(W->GetCloseButton()))});
			Pieces.Add({TEXT("grid"), Local(RectOf(W->GetGrid()))});
			Pieces.Add({TEXT("first_slot"), Local(RectOf(W->GetSlot(0)))});
			Pieces.Add({TEXT("second_slot"), Local(RectOf(W->GetSlot(1)))});
			if (W->IsScrolling())
			{
				Pieces.Add({TEXT("scrollbar"), Local(RectOf(W->GetScrollBox()->GetBar()))});
			}
			// Pinned: the head is hidden, so its pieces are not on the picture (the json gives them for the Quick-show one).
			const bool bHead = !Shot.bPinned || Shot.bQuickShow;

			// The made-up items' slots.
			TArray<FIntRect> MadeUp;
			for (int32 I = 0; I < 14; ++I)
			{
				MadeUp.Add(Local(RectOf(W->GetSlot(I))));
			}
			if (PersonalUIWholePicture::Compared(Step))
			{
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Base, MadeUp);
			}
			if (PersonalUIWholePicture::At(Step))
			{
				// Plan 48 fixes: no palette rectangles at this step.
				continue;
			}
			FPicture Reference;
			if (!bRef || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Shot.Name), Reference))
			{
				AddInfo(At + TEXT(": no reference for ") + Shot.Name);
				continue;
			}
			SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
			const TSharedPtr<FJsonObject>* RefObject = nullptr;
			if (!TestTrue(At + TEXT(": the json has ") + Shot.Name, (*StepObject)->TryGetObjectField(Shot.Name, RefObject)))
			{
				continue;
			}
			const TSharedPtr<FJsonObject>& Ref = *RefObject;
			TestEqual(At + TEXT(": ") + Shot.Name + TEXT(" columns"), Shot.Steps.X, int32(Ref->GetNumberField(TEXT("columns"))));
			double Worst = 0.0;
			FString WorstPiece;
			for (const TPair<FString, FIntRect>& Piece : Pieces)
			{
				if (!bHead && (Piece.Key == TEXT("head") || Piece.Key == TEXT("name") || Piece.Key == TEXT("pin") || Piece.Key == TEXT("close")))
				{
					continue;
				}
				const TArray<FRefRect> R = RefRects(Ref, Piece.Key);
				if (!TestTrue(At + TEXT(": the reference has ") + Piece.Key, R.Num() == 1))
				{
					continue;
				}
				const FIntRect& C = Piece.Value;
				const double Diffs[] = {C.Min.X - R[0].X, C.Min.Y - R[0].Y, C.Width() - R[0].W, C.Height() - R[0].H};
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
				const FString Text = FString::Printf(TEXT("%s: %s %s within 2 px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, Shot.Name, *Piece.Key,
					C.Min.X, C.Min.Y, C.Width(), C.Height(), R[0].X, R[0].Y, R[0].W, R[0].H);
				TestTrue(Text, Largest <= 2.0);
			}
			// Pixels, leaving out the item icons (examples in the reference), the name (another font engine) and the scrollbar's
			// handle (a fixed example).
			TArray<FIntRect> Skip;
			auto SkipRect = [&](const FIntRect& R, int32 Grow) { Skip.Add(FIntRect(R.Min - FIntPoint(Grow, Grow), R.Max + FIntPoint(Grow, Grow))); };
			for (int32 I = 0; I < 14; ++I)
			{
				SkipRect(Local(RectOf(W->GetSlot(I))), 2);
			}
			SkipRect(Local(RectOf(W->GetNameBox())), 2);
			// 2026-11-29: pinned, the reference shows the window's ground and line (only the head hidden), compared as the others.
			if (W->IsScrolling())
			{
				const FIntRect Bar = Local(RectOf(W->GetScrollBox()->GetBar()));
				const int32 Cap = PersonalUISizes::Px(ESize::ScrollArrow, Step);
				Skip.Add(FIntRect(Bar.Min.X, Bar.Min.Y + Cap, Bar.Max.X, Bar.Max.Y - Cap));
			}
			double Sum = 0;
			int64 Count = 0, Over = 0;
			FPicture Diff = Client;
			for (int32 Y = 0; Y < FMath::Min(Client.H, Reference.H); ++Y)
			{
				for (int32 X = 0; X < FMath::Min(Client.W, Reference.W); ++X)
				{
					const FIntPoint P(X, Y);
					const bool bSkip = Skip.ContainsByPredicate([&P](const FIntRect& R) { return R.Contains(P); });
					const FColor A = Client.At(X, Y), B = Reference.At(X, Y);
					const int32 DR = FMath::Abs(A.R - B.R), DG = FMath::Abs(A.G - B.G), DB = FMath::Abs(A.B - B.B);
					const uint8 V = uint8(FMath::Min(255, FMath::Max3(DR, DG, DB) * 4));
					Diff.Pixels[Y * Diff.W + X] = bSkip ? FColor(0, 0, 60) : FColor(V, V, V);
					if (bSkip)
					{
						continue;
					}
					Sum += (DR + DG + DB) / 3.0;
					++Count;
					Over += FMath::Max3(DR, DG, DB) > 24 ? 1 : 0;
				}
			}
			SavePng(Base + TEXT("_diff.png"), Diff);
			const double Mean = Count ? Sum / Count : 0.0, Share = Count ? double(Over) / Count : 0.0;
			Summary.Add(FString::Printf(TEXT("%s | %d | %.2f (%s) | %.2f, %.2f%% | %dx%d, %dx%d"), Shot.Name, Step, Worst, *WorstPiece, Mean, Share * 100.0, Client.W, Client.H, Reference.W, Reference.H));
			AddInfo(Summary.Last());
			TestTrue(At + TEXT(": ") + Shot.Name + TEXT(": the client's size is the reference's"), Client.W == Reference.W && Client.H == Reference.H);
			TestTrue(FString::Printf(TEXT("%s: %s: pixels match the reference (mean %.2f, share > 24 %.2f%%)"), *At, Shot.Name, Mean, Share * 100.0), Mean <= 1.5 && Share <= 0.01);
		}
		D.Options = FPersonalUIDeskOptions();

		// The name's capitals on the middle of the head row (stage B's measure), in the window and in Rename Pack's field.
		{
			PersonalUIPackWindows::HideAll();
			FPersonalUIBackpackSnapshot H = S;
			H.Packs[1].Name = TEXT("HHHH");
			PersonalUIBackpack::SetSnapshotForTests(&H);
			const int32 Pack = H.Packs[1].Guid;
			PersonalUIPackWindows::Open(Pack, EPersonalUIPressLook::Ready);
			PersonalUIWindows::SetPinned(PersonalUIPackWindows::IdFor(Pack), false);
			D.MoveTo(PersonalUIPackWindows::IdFor(Pack), FIntPoint(M, M));
			Render(Root, Screen);
			const FPicture Shot = Render(Root, Screen);
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Pack);
			if (W)
			{
				const FIntRect Head = RectOf(W->GetHead());
				const FIntRect Name = RectOf(W->GetNameBox());
				const FCaps Caps = MeasureCaps(Shot, FIntRect(Name.Min.X, Head.Min.Y, Name.Max.X, Head.Max.Y));
				const double Middle = Head.Min.Y + Head.Height() / 2.0;
				TestTrue(At + FString::Printf(TEXT(": the window's name centered on the head row (off %+.2f px)"), Caps.Middle() - Middle), Caps.bFound && FMath::Abs(Caps.Middle() - Middle) <= 0.6);
				Summary.Add(FString::Printf(TEXT("Name capitals | %d | off the head row's middle %+.2f px"), Step, Caps.Middle() - Middle));
			}
			PersonalUIPackWindows::HideAll();
			PersonalUIBackpack::SetSnapshotForTests(&S);
		}

		// Stage D4 1b: Rename Pack's field in a pack window's head (as high as the head, up to Pin, at most 162 css px), its text centered.
		{
			PersonalUIPackWindows::HideAll();
			FPersonalUIBackpackSnapshot H = S;
			H.Packs[1].Name = TEXT("HHHH");
			PersonalUIBackpack::SetSnapshotForTests(&H);
			const int32 Pack = H.Packs[1].Guid;
			FPersonalUIWindowSaved Saved;
			Saved.bHasSize = true;
			Saved.Steps = FIntPoint(8, 3);
			OpenPacks().SetPackWindowState(Pack, Saved);
			PersonalUIPackWindows::Open(Pack, EPersonalUIPressLook::Ready);
			D.MoveTo(PersonalUIPackWindows::IdFor(Pack), FIntPoint(M, M));
			PersonalUIPackNames::BeginRename(Pack, true);
			Render(Root, Screen);
			Render(Root, Screen);
			const FPicture Shot = Render(Root, Screen);
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Pack);
			if (TestTrue(At + TEXT(": the window's field shows"), W.IsValid() && W->IsFieldShown()))
			{
				const FIntRect Head = RectOf(W->GetHead()), Field = RectOf(W->GetNameBox()), Close = RectOf(W->GetCloseButton());
				TestEqual(At + TEXT(": the field as high as the head"), Field.Height(), Head.Height());
				TestTrue(At + FString::Printf(TEXT(": the field up to Close, at most 162 css px (%d wide)"), Field.Width()), Field.Width() <= Css(162.f, Step) && Field.Max.X <= Close.Min.X);
				const FIntRect WR = D.Rect(W->GetWindowId());
				SavePng(Out / FString::Printf(TEXT("%d/PackWindow_RenameField.png"), Step), Crop(Shot, FIntRect(WR.Min - FIntPoint(M, M), WR.Max + FIntPoint(M, M))));
				const FCaps Caps = MeasureCaps(Shot, FIntRect(Field.Min.X + Css(3.f, Step), Field.Min.Y + 1, Field.Max.X - Css(3.f, Step), Field.Max.Y - 1));
				const double Middle = Field.Min.Y + Field.Height() / 2.0;
				TestTrue(At + FString::Printf(TEXT(": the window field's text centered (off %+.2f px)"), Caps.Middle() - Middle), Caps.bFound && FMath::Abs(Caps.Middle() - Middle) <= 0.6);
				Summary.Add(FString::Printf(TEXT("Window field capitals | %d | off the field's middle %+.2f px; field %dx%d"), Step, Caps.Middle() - Middle, Field.Width(), Field.Height()));
			}
			PersonalUIPackNames::Cancel(TEXT("test"));
			PersonalUIPackWindows::HideAll();
			PersonalUIBackpack::SetSnapshotForTests(&S);
		}

		// Heading_Rename: a block heading (700 css px, its gems) with the field in place of the name.
		{
			TArray<FPersonalUIHeadingGem> Gems;
			for (const TCHAR* Gem : SPersonalUIBackpackPage::BlockGemNames())
			{
				// Inventory sort (2026-12-05): Sort has the Sort by Item Type symbol.
				Gems.Add({FString(Gem) == TEXT("Sort") ? FString(TEXT("sort_by_item_type")) : FString(Gem).ToLower().Replace(TEXT(" "), TEXT("_")), false});
			}
			const TSharedRef<SPersonalUIHeading> Heading = SNew(SPersonalUIHeading)
				.WidthCss(700)
				.TailCss(110)
				.Gems(Gems)
				.ForceLook(EPersonalUIPressLook::Ready)
				.NameWidget(PersonalUIPackNames::MakeField(0, TEXT("Salvage")))
				.NameWidthCss(PersonalUIPackNames::FieldWidthCss);
			const FIntPoint Size(Css(796.f, Step), Css(120.f, Step));
			const TSharedRef<SWidget> HRoot = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().Padding(float(M), float(M), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)[SNew(SPersonalUIScaler)[Heading]];
			Render(HRoot, Size);
			const FPicture Client = Render(HRoot, Size);
			const FString Base = Out / FString::Printf(TEXT("%d/Heading_Rename"), Step);
			SavePng(Base + TEXT(".png"), Client);
			const FIntRect HeadingRect = RectOf(Heading), Field = RectOf(Heading->GetName());
			// The field's capitals (HHHH would be needed for the measure; Salvage's capital S): reported.
			const TSharedPtr<FJsonObject>* RefObject = nullptr;
			FPicture Reference;
			if (PersonalUIWholePicture::Compared(Step))
			{
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, TEXT("Heading_Rename"), Client, Base);
			}
			if (PersonalUIWholePicture::At(Step))
			{
				// Plan 48 fixes: no palette rectangles at this step.
			}
			else if (bRef && (*StepObject)->TryGetObjectField(TEXT("Heading_Rename"), RefObject)
				&& LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/Heading_Rename.png"), Step), Reference))
			{
				SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
				const TSharedPtr<FJsonObject>& Ref = *RefObject;
				TArray<TPair<FString, FIntRect>> Pieces = {{TEXT("heading"), HeadingRect}, {TEXT("name_field"), Field}};
				for (int32 G = 0; G < Heading->GetGems().Num(); ++G)
				{
					// Automation build 1: two gems in the last two of the reference's four places.
					Pieces.Add({FString::Printf(TEXT("gems %d"), G + 3), RectOf(Heading->GetGems()[G])});
				}
				double Worst = 0.0;
				for (const TPair<FString, FIntRect>& Piece : Pieces)
				{
					FString Key = Piece.Key, Index;
					int32 N = 0;
					if (Piece.Key.Split(TEXT(" "), &Key, &Index))
					{
						N = FCString::Atoi(*Index) - 1;
					}
					const TArray<FRefRect> R = RefRects(Ref, Key);
					if (!TestTrue(At + TEXT(": Heading_Rename has ") + Piece.Key, R.IsValidIndex(N)))
					{
						continue;
					}
					const FIntRect& C = Piece.Value;
					const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - R[N].X), FMath::Abs(C.Min.Y - R[N].Y)), FMath::Max(FMath::Abs(C.Width() - R[N].W), FMath::Abs(C.Height() - R[N].H)));
					Worst = FMath::Max(Worst, Largest);
					const FString Text = FString::Printf(TEXT("%s: Heading_Rename %s within 2 px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, *Piece.Key,
						C.Min.X, C.Min.Y, C.Width(), C.Height(), R[N].X, R[N].Y, R[N].W, R[N].H);
					TestTrue(Text, Largest <= 2.0);
				}
				// Pixels, leaving out the field's text and the gems' symbols (the reference draws the four gems as examples).
				TArray<FIntRect> Skip = {FIntRect(Field.Min + FIntPoint(Css(4.f, Step), Css(3.f, Step)), Field.Max - FIntPoint(Css(4.f, Step), Css(3.f, Step)))};
				// Inventory sort (2026-12-05): the reference's first gem (Sort by Item Type's old place) is the line now.
				// Automation build 1 (2026-12-05): its second gem's place too (two gems in the last two places).
				if (const TArray<FRefRect> Old = RefRects(Ref, TEXT("gems")); Old.Num() == 4)
				{
					for (int32 G = 0; G < 2; ++G)
					{
						Skip.Add(FIntRect(FMath::FloorToInt(Old[G].X) - 3, FMath::FloorToInt(Old[G].Y) - 3, FMath::CeilToInt(Old[G].X + Old[G].W) + 3, FMath::CeilToInt(Old[G].Y + Old[G].H) + 3));
					}
				}
				double Sum = 0;
				int64 Count = 0, Over = 0;
				for (int32 Y = 0; Y < FMath::Min(Client.H, Reference.H); ++Y)
				{
					for (int32 X = 0; X < FMath::Min(Client.W, Reference.W); ++X)
					{
						if (Skip.ContainsByPredicate([X, Y](const FIntRect& R) { return R.Contains(FIntPoint(X, Y)); }))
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
				Summary.Add(FString::Printf(TEXT("Heading_Rename | %d | %.2f | %.2f, %.2f%% | %dx%d, %dx%d"), Step, Worst, Mean, Share * 100.0, Client.W, Client.H, Reference.W, Reference.H));
				AddInfo(Summary.Last());
				TestTrue(At + TEXT(": Heading_Rename: the client's size is the reference's"), Client.W == Reference.W && Client.H == Reference.H);
				TestTrue(FString::Printf(TEXT("%s: Heading_Rename: pixels match the reference (mean %.2f, share > 24 %.2f%%)"), *At, Mean, Share * 100.0), Mean <= 1.5 && Share <= 0.01);
			}
			// Text centering in the field: HHHH's capitals on its middle.
			const TSharedRef<SPersonalUIHeading> HHeading = SNew(SPersonalUIHeading).WidthCss(700).NameWidget(PersonalUIPackNames::MakeField(0, TEXT("HHHH"))).NameWidthCss(PersonalUIPackNames::FieldWidthCss);
			const TSharedRef<SWidget> CRoot = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().Padding(float(M), float(M), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)[SNew(SPersonalUIScaler)[HHeading]];
			Render(CRoot, Size);
			const FPicture Shot = Render(CRoot, Size);
			const FIntRect F2 = RectOf(HHeading->GetName());
			const FCaps Caps = MeasureCaps(Shot, FIntRect(F2.Min.X + Css(3.f, Step), F2.Min.Y + 1, F2.Max.X - Css(3.f, Step), F2.Max.Y - 1));
			const double Middle = F2.Min.Y + F2.Height() / 2.0;
			TestTrue(At + FString::Printf(TEXT(": the field's text centered (off %+.2f px)"), Caps.Middle() - Middle), Caps.bFound && FMath::Abs(Caps.Middle() - Middle) <= 0.6);
			Summary.Add(FString::Printf(TEXT("Field capitals | %d | off the field's middle %+.2f px"), Step, Caps.Middle() - Middle));
		}

		// A window with selected and protected items and the drop outline (a drag from the page held over its slot), and the
		// Pack Window gem drawn on.
		{
			PersonalUIPackWindows::HideAll();
			const int32 Pack = S.Packs[1].Guid;
			FPersonalUIWindowSaved Saved;
			Saved.bHasSize = true;
			Saved.Steps = FIntPoint(8, 3);
			OpenPacks().SetPackWindowState(Pack, Saved);
			PersonalUIPackWindows::Open(Pack, EPersonalUIPressLook::Ready);
			D.MoveTo(PersonalUIPackWindows::IdFor(Pack), FIntPoint(M, M));
			Render(Root, Screen);
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Pack);
			if (W)
			{
				Selection().Set({S.Packs[1].Items[0].Guid, S.Packs[1].Items[1].Guid});
				OpenPacks().SetItemProtected(S.Packs[1].Items[4].Guid, true);
				BeginDrag(S.Packs[1].Items[0].Guid, FVector2D(MidOf(RectOf(W->GetSlot(0)))));
				DragTo(FVector2D(MidOf(RectOf(W->GetSlot(18)))));
				Render(Root, Screen);
				const FPicture Shot = Render(Root, Screen);
				SavePng(Out / FString::Printf(TEXT("%d/PackWindow_Outlines.png"), Step), Crop(Shot, FIntRect(D.Rect(W->GetWindowId()).Min - FIntPoint(M, M), D.Rect(W->GetWindowId()).Max + FIntPoint(M, M))));
				TestEqual(At + TEXT(": a selected item's outline"), W->GetSlot(1)->GetOutlineName(), FName(TEXT("slot_selected")));
				TestTrue(At + TEXT(": a protected item's mark"), W->GetSlot(4)->IsMarkShown() && W->GetSlot(4)->GetOutlineName().IsNone());
				TestEqual(At + TEXT(": the drop outline"), W->GetSlot(18)->GetOutlineName(), FName(TEXT("slot_drop")));
				CancelDrag();
				Selection().Clear();
				OpenPacks().SetItemProtected(S.Packs[1].Items[4].Guid, false);

				// The dragged item during a retail drag over the window: retail's icon is hidden under it; the item at the pointer.
				FPersonalUIBackpackEnv E;
				E.GetRetailDrag = [](FPersonalUIBackpackRetailDrag& Drag) { Drag.Item = 0x70002001; Drag.Amount = 1; return true; };
				E.ItemOf = [](int32 Guid, FPersonalUIBackpackItem& Item) { Item = PersonalUIBackpackTests::Item(Guid, TEXT("Chest Item")); return true; };
				E.IsOverNewWindow = [](FVector2D) { return true; };
				SetEnvForTests(&E);
				const FVector2D Pointer = FVector2D(MidOf(RectOf(W->GetSlot(20))));
				PersonalUIBackpack::SetPointerForTests(Pointer);
				RetailDragTo(Pointer);
				TestEqual(At + TEXT(": retail's item is drawn at the pointer"), RetailDragShown(), 0x70002001);
				Render(Root, Screen);
				const FPicture Ghost = Render(Root, Screen);
				SavePng(Out / FString::Printf(TEXT("%d/PackWindow_RetailDrag.png"), Step), Crop(Ghost, FIntRect(D.Rect(W->GetWindowId()).Min - FIntPoint(M, M), D.Rect(W->GetWindowId()).Max + FIntPoint(M, M))));
				// The flat icon's color (FlatArt) at the pointer, over an empty slot of the window.
				const FColor C = Ghost.At(FMath::RoundToInt(Pointer.X), FMath::RoundToInt(Pointer.Y));
				TestTrue(At + FString::Printf(TEXT(": the item's icon at the pointer (%d,%d,%d)"), C.R, C.G, C.B), FMath::Abs(C.R - 0x8a) <= 6 && FMath::Abs(C.G - 0x5a) <= 6 && FMath::Abs(C.B - 0x2a) <= 6);
				SetEnvForTests(nullptr);
				const FPersonalUIBackpackEnv None;
				SetEnvForTests(&None);
				PersonalUIBackpack::SetPointerForTests(TOptional<FVector2D>());
			}
			// The gem drawn on: the page's Pack Window gem while the window is open.
			OpenPacks().SetOpen(S.Packs[1], true);
			const FString PageId = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
			D.MoveTo(PageId, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
			Render(Root, Screen);
			const FPicture Shot = Render(Root, Screen);
			const TSharedRef<SPersonalUIBackpackPage> Page = PersonalUIBackpack::Pages().Last();
			if (const TSharedPtr<SPersonalUIHeading> Heading = Page->GetBlockHeading(S.Packs[1].Guid))
			{
				const TSharedPtr<SPersonalUIGem> Gem = Heading->GetGems()[1];
				TestTrue(At + TEXT(": the Pack Window gem drawn on"), Gem->IsOn() && Gem->GetBodyName().ToString().Contains(TEXT("on")));
				const FIntRect H = RectOf(Heading);
				SavePng(Out / FString::Printf(TEXT("%d/Heading_PackWindowOn.png"), Step), Crop(Shot, FIntRect(H.Min - FIntPoint(M / 2, M / 2), H.Max + FIntPoint(M / 2, M / 2))));
			}
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIPackWindows::HideAll();
		}
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}
// ---------------------------------------------------------------------------------------------------------------------------
// Stage D5: the target bar and the split box.

namespace PersonalUIBackpackTests
{
	FPersonalUITargetSelection TargetOf(int32 Guid, const TCHAR* Name, TOptional<float> Health = TOptional<float>())
	{
		FPersonalUITargetSelection S;
		S.bValid = Guid != 0;
		S.Guid = Guid;
		S.Name = Name;
		S.bShowHealth = Health.IsSet();
		S.Health = Health.Get(1.f);
		return S;
	}
}

// The bar (2026-11-28: the retail toolbar's layout, always shown): the selection it shows for a creature (the share followed), a
// player, an item, an own stack (its count first), a door, nothing; its size; its first place, moving by the lock rule, its saved
// place, kept on screen at every step, outside the desk's order and snapping, Escape not closing it; on screen with nothing selected.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITargetBarBarTest, "ACE.Personal.UI.TargetBar.Bar",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITargetBarBarTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUITargetBar;
	FFixture Fixture(TEXT("TargetBar.json"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIBackpackSnapshot S = MakeActionInventory();
	PersonalUIBackpack::SetSnapshotForTests(&S);
	SetSelectionForTests(FPersonalUITargetSelection());
	TestEqual(TEXT("nothing selected: the bar is shown"), Form(), EForm::Bar);
	TestFalse(TEXT("nothing selected: no selection"), PersonalUITargetBar::Selection().bValid);
	SetSelectionForTests(TargetOf(0x70000010, TEXT("Young Mosswart")));
	TestTrue(TEXT("a creature before its health is known: its name, no health"), PersonalUITargetBar::Selection().bValid && !PersonalUITargetBar::Selection().bShowHealth && Form() == EForm::Bar);
	SetSelectionForTests(TargetOf(0x70000010, TEXT("Young Mosswart"), 0.62f));
	TestTrue(TEXT("a creature with its share"), PersonalUITargetBar::Selection().bShowHealth && FMath::IsNearlyEqual(PersonalUITargetBar::Selection().Health, 0.62f));
	SetSelectionForTests(TargetOf(0x70000010, TEXT("Young Mosswart"), 0.3f));
	TestTrue(TEXT("the share followed live"), FMath::IsNearlyEqual(PersonalUITargetBar::Selection().Health, 0.3f));
	SetSelectionForTests(TargetOf(0x70000030, TEXT("Iron Door")));
	TestEqual(TEXT("a door: the bar, its name"), PersonalUITargetBar::Selection().Name, FString(TEXT("Iron Door")));
	const int32 Stack = S.Packs[0].Items[2].Guid;
	SetSelectionForTests(TargetOf(Stack, TEXT("Healing Potion")));
	TestEqual(TEXT("an own stack: its count first, as its tooltip"), PersonalUITargetBar::Selection().Name, FString(TEXT("12 Healing Potions")));
	// 2026-11-29: the box 350 by 69 (an 8-slot pack window's width), the thin line and the dark edge outside it (1 css px each).
	TestEqual(TEXT("the size: 354 by 73 css px (the box 350 by 69 and the pack window's frame); the split window 294 by 63"),
		FString::Printf(TEXT("%s %s"), *SizePx(EForm::Bar, 100).ToString(), *SizePx(EForm::Split, 100).ToString()), FString(TEXT("X=354 Y=73 X=294 Y=63")));
	{
		// A place saved before the gold frame went (no size in its state) is kept by its top-left corner.
		FPersonalUIDesk& D0 = PersonalUIWindows::Desk();
		D0.SetScreen(FIntPoint(1600, 1000), 100);
		FPersonalUIWindowSaved Old;
		Old.bHasPlace = true;
		Old.Place = FVector2D(500.0 / (1600 - 348), 300.0 / (1000 - 72));
		D0.SetSaved(TEXT("TargetBar"), &Old);
		TestEqual(TEXT("an old saved place: the same top-left corner"), RectPx().Min, FIntPoint(500, 300));
		MoveTo(FIntPoint(500, 300));
		TestEqual(TEXT("saved again: the same top-left corner"), RectPx().Min, FIntPoint(500, 300));
		TestTrue(TEXT("saved again: with the box's size"), D0.FindSaved(TEXT("TargetBar")) && D0.FindSaved(TEXT("TargetBar"))->bHasSize);
		ResetPlace();
	}

	// The place: the top center, 12 css px under the top edge, at every step; moving only by the windows' rule.
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		D.SetScreen(FIntPoint(Css(1600.f, Step), Css(1000.f, Step)), Step);
		ResetPlace();
		SetSelectionForTests(TargetOf(0x70000010, TEXT("Young Mosswart"), 0.5f));
		const FIntRect R = RectPx();
		TestEqual(FString::Printf(TEXT("%d%%: first at 12 css px under the top"), Step), R.Min.Y, Css(12.f, Step));
		TestTrue(FString::Printf(TEXT("%d%%: centered"), Step), FMath::Abs((R.Min.X + R.Max.X) / 2 - D.GetScreen().X / 2) <= 1);
		// Kept on screen: moved past every edge, it stays whole.
		D.Options = FPersonalUIDeskOptions();
		for (const FIntPoint To : {FIntPoint(-500, -500), FIntPoint(100000, 100000)})
		{
			MoveTo(To);
			const FIntRect M = RectPx();
			TestTrue(FString::Printf(TEXT("%d%%: kept on screen (%s)"), Step, *M.ToString()), M.Min.X >= 0 && M.Min.Y >= 0 && M.Max.X <= D.GetScreen().X && M.Max.Y <= D.GetScreen().Y);
		}
	}
	PersonalUIScale::SetTestStep(100);
	D.SetScreen(FIntPoint(1600, 1000), 100);
	ResetPlace();
	D.Options = FPersonalUIDeskOptions();
	TestFalse(TEXT("the UI locked, no Quick-show: it does not move"), CanMoveNow());
	D.Options.bQuickShow = true;
	TestTrue(TEXT("Quick-show held: it moves"), CanMoveNow());
	D.Options.bQuickShow = false;
	D.Options.bUiLocked = false;
	TestTrue(TEXT("the UI unlocked: a plain drag moves it"), CanMoveNow());
	D.Options = FPersonalUIDeskOptions();
	MoveTo(FIntPoint(300, 400));
	TestEqual(TEXT("moved"), RectPx().Min, FIntPoint(300, 400));
	{
		// Kept in the windows' file.
		FString Text;
		FFileHelper::LoadFileToString(Text, *PersonalUIWindows::SavePath());
		TestTrue(TEXT("its place is in the windows' file"), Text.Contains(TEXT("\"TargetBar\"")));
	}
	// Another selection does not move it.
	SetSelectionForTests(TargetOf(0x70000020, TEXT("Iron Sword")));
	TestEqual(TEXT("another selection: the same place"), RectPx().Min, FIntPoint(300, 400));
	// Not a window of the desk: no part in its order or snapping; Escape does not close it.
	TestTrue(TEXT("not in the desk's order"), !D.Order().Contains(TEXT("TargetBar")) && D.FindSpec(TEXT("TargetBar")) == nullptr);
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	PersonalUIBackpack::TickActions();
	FPersonalNewInterface::HandleEscape(false);
	TestEqual(TEXT("Escape does not close the bar"), Form(), EForm::Bar);
	// On screen: the bar with nothing selected, drawn at its place; a selection shows its name and meter (the host keeps it up to date).
	{
		FHitScene Scene(Host(), FIntPoint(1600, 1000));
		SetSelectionForTests(FPersonalUITargetSelection());
		Scene.Paint();
		TestTrue(TEXT("on screen, nothing selected: drawn at its place"), RectOf(Bar()) == RectPx());
		TestTrue(TEXT("on screen, nothing selected: no name"), Bar()->GetShownName().IsEmpty() && !Bar()->GetNameBox());
		SetSelectionForTests(TargetOf(0x70000030, TEXT("Iron Door")));
		Scene.Paint();
		TestEqual(TEXT("on screen, a door selected: the name"), Bar()->GetShownName(), FString(TEXT("Iron Door")));
		SetSelectionForTests(TargetOf(0x70000010, TEXT("Young Mosswart"), 0.4f));
		Scene.Paint();
		TestTrue(TEXT("on screen, a creature: the health meter follows"), Bar()->GetMeter() == PersonalUITargetToolbar::EMeter::Health && FMath::IsNearlyEqual(Bar()->GetMeterShare(), 0.4f));
	}
	ResetPlace();
	return true;
}

// 2026-11-29 (gvbz): an 8-slot pack window, the target window and the Auxiliary Menu lined up. Snapped one under another (real drags, in
// each order, at every step), their left and right edges and their thin lines are on the same pixel columns and nothing shows between
// them; the Shortcut Menu at 100% snapped over a 12-slot pack window has its twelve slots on the pack window's columns.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUILineUpTest, "ACE.Personal.UI.ShortcutBars.LineUp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUILineUpTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	namespace SB = PersonalUIShortcutBars;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	const bool bPictures = !GUsingNullRHI && FApp::CanEverRender();
	FFixture Fixture(TEXT("LineUp.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	FPersonalUIBackpackSnapshot S = MakeInventory(2);
	PersonalUIBackpack::SetSnapshotForTests(&S);
	const int32 Pack8 = S.Packs[1].Guid, Pack12 = S.Packs[2].Guid;
	const FString Id8 = PersonalUIPackWindows::IdFor(Pack8), Id12 = PersonalUIPackWindows::IdFor(Pack12);
	const FString HudPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIBackpack/LineUp.hud.json");
	IFileManager::Get().Delete(*HudPath, false, true, true);
	PersonalUIHud::SetSavePathForTests(HudPath);
	PersonalUIHud::SetCharacterForTests(TEXT("test/lineup"));
	SB::ResetForTests();
	SB::SetFolderForTests(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIBackpack/LineUp.bars"));
	SB::SetCharacterForTests(TEXT("Test Server"), Player);
	PersonalUITargetBar::SetSnapTargetForTests(true);
	ON_SCOPE_EXIT
	{
		PersonalUITargetBar::SetSnapTargetForTests(false);
		PersonalUIWindows::CloseAll();
		SB::ResetForTests();
		PersonalUIHud::SetSavePathForTests(FString());
		PersonalUIHud::SetCharacterForTests(FString());
	};
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FString Out = PictureDir() / TEXT("LineUp");
	TArray<FString> Summary;
	const FString Target = TEXT("TargetBar");
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1600.f, Step), Css(1000.f, Step));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		// The UI unlocked: windows move by a plain drag (the windows' rule).
		D.Options.bUiLocked = false;
		PersonalUIWindows::CloseAll();
		PersonalUIPackWindows::HideAll();
		{
			FPersonalUIWindowSaved Saved;
			Saved.bHasSize = true;
			Saved.Steps = FIntPoint(8, 3);
			OpenPacks().SetPackWindowState(Pack8, Saved);
			Saved.Steps = FIntPoint(12, 2);
			OpenPacks().SetPackWindowState(Pack12, Saved);
		}
		PersonalUIPackWindows::Open(Pack8, EPersonalUIPressLook::Ready);
		SB::SyncWindowsForTests();
		PersonalUIWindows::Close(SB::MainId, TEXT("test"));
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]]
			+ SOverlay::Slot()[PersonalUITargetBar::Host()];
		FHitScene Scene(Root, Screen);
		Scene.Paint();
		auto RectFor = [&](const FString& Id) { return Id == Target ? PersonalUITargetBar::RectPx() : D.Rect(Id); };
		// A drag of a window to a wanted top left, near where it snaps: the desk's drag (as the frame window's mouse drives it) and the
		// target bar's (as its own mouse drives it). The UI is unlocked, so a plain drag moves them.
		auto DragTo = [&](const FString& Id, FIntPoint Wanted)
		{
			if (Id == Target)
			{
				PersonalUITargetBar::DragTo(Wanted, false);
				PersonalUITargetBar::EndMove();
			}
			else
			{
				const FIntRect R = D.Rect(Id);
				if (TestTrue(Id + TEXT(": the drag begins"), D.BeginDrag(Id, EPersonalUIZone::Move)))
				{
					D.DragTo(Wanted - R.Min, false);
					D.EndDrag();
				}
			}
			Scene.Paint();
		};
		const TArray<FString> Ids = {Id8, Target, SB::AuxId};
		const TArray<TArray<int32>> Orders = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};
		for (const TArray<int32>& Order : Orders)
		{
			const FString Name = FString::Printf(TEXT("%s, %s, %s"), *Ids[Order[0]], *Ids[Order[1]], *Ids[Order[2]]);
			// The first anywhere; each next a few pixels off under the one before: the drag snaps it there.
			DragTo(Ids[Order[0]], FIntPoint(Css(300.f, Step), Css(200.f, Step)));
			for (int32 K = 1; K < 3; ++K)
			{
				const FIntRect Above = RectFor(Ids[Order[K - 1]]);
				DragTo(Ids[Order[K]], FIntPoint(Above.Min.X + Css(3.f, Step), Above.Max.Y + Css(4.f, Step)));
			}
			const FIntRect R0 = RectFor(Ids[Order[0]]), R1 = RectFor(Ids[Order[1]]), R2 = RectFor(Ids[Order[2]]);
			const FString Rects = FString::Printf(TEXT("%s | %s | %s"), *R0.ToString(), *R1.ToString(), *R2.ToString());
			Summary.Add(FString::Printf(TEXT("%s: %s: %s"), *At, *Name, *Rects));
			TestTrue(FString::Printf(TEXT("%s: %s: the same left and right edges (%s)"), *At, *Name, *Rects),
				R0.Min.X == R1.Min.X && R1.Min.X == R2.Min.X && R0.Max.X == R1.Max.X && R1.Max.X == R2.Max.X);
			TestTrue(FString::Printf(TEXT("%s: %s: one under another, no gap and no overlap (%s)"), *At, *Name, *Rects), R1.Min.Y == R0.Max.Y && R2.Min.Y == R1.Max.Y);
			if (!bPictures || Order != Orders[0] && Order != Orders[3])
			{
				continue;
			}
			// The pixels: the thin line on the same column at both sides of all three, and no world ground in the seams.
			Render(Root, Screen);
			const FPicture P = Render(Root, Screen);
			const int32 One = PersonalUISizes::Px(PersonalUISizes::ESize::Outline, Step);
			const FColor Line = PersonalUIPaint::ThinLine().ToFColor(true), World = P.At(2, 2);
			auto Near = [](const FColor& A, const FColor& B, int32 Tol) { return FMath::Abs(A.R - B.R) <= Tol && FMath::Abs(A.G - B.G) <= Tol && FMath::Abs(A.B - B.B) <= Tol; };
			int32 LineMisses = 0, SeamWorld = 0;
			for (const FIntRect& R : {R0, R1, R2})
			{
				// Plan 48: the line's corner pixel is rounded (79% line over the dark edge), so the column is checked between its corners.
				for (int32 Y = R.Min.Y + 2 * One; Y < R.Max.Y - 2 * One; ++Y)
				{
					for (const int32 X : {R.Min.X + One, R.Max.X - 1 - One})
					{
						for (int32 T = 0; T < One; ++T)
						{
							LineMisses += Near(P.At(X + (X == R.Min.X + One ? T : -T), Y), Line, 10) ? 0 : 1;
						}
					}
				}
			}
			for (const int32 Seam : {R1.Min.Y, R2.Min.Y})
			{
				for (int32 X = R0.Min.X; X < R0.Max.X; ++X)
				{
					SeamWorld += Near(P.At(X, Seam - 1), World, 2) || Near(P.At(X, Seam), World, 2) ? 1 : 0;
				}
			}
			const FIntRect All(R0.Min, FIntPoint(R0.Max.X, R2.Max.Y));
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Order == Orders[0] ? TEXT("PackTargetAux") : TEXT("TargetAuxPack")), Crop(P, FIntRect(All.Min - FIntPoint(8, 8), All.Max + FIntPoint(8, 8))));
			// The edges 8 times larger: the left and right columns of the stack.
			for (const bool bLeft : {true, false})
			{
				const int32 X = bLeft ? All.Min.X : All.Max.X - 4 * One;
				const FPicture Edge = Crop(P, FIntRect(X - 2 * One, All.Min.Y - 2 * One, X + 6 * One, All.Max.Y + 2 * One));
				FPicture Big;
				Big.W = Edge.W * 8;
				Big.H = Edge.H * 8;
				Big.Pixels.SetNum(Big.W * Big.H);
				for (int32 Y = 0; Y < Big.H; ++Y) for (int32 BX = 0; BX < Big.W; ++BX) Big.Pixels[Y * Big.W + BX] = Edge.At(BX / 8, Y / 8);
				SavePng(Out / FString::Printf(TEXT("%d/%s_%s_8x.png"), Step, Order == Orders[0] ? TEXT("PackTargetAux") : TEXT("TargetAuxPack"), bLeft ? TEXT("left") : TEXT("right")), Big);
			}
			TestEqual(FString::Printf(TEXT("%s: %s: the thin lines on the edges' columns"), *At, *Name), LineMisses, 0);
			TestEqual(FString::Printf(TEXT("%s: %s: nothing of the world between them"), *At, *Name), SeamWorld, 0);
		}
		// The Shortcut Menu (its own scale 100%) snapped over a 12-slot pack window, right edges in line: the twelve slots on the same columns.
		PersonalUIWindows::Close(SB::AuxId, TEXT("test"));
		PersonalUIPackWindows::Close(Pack8, TEXT("hidden"));
		PersonalUIPackWindows::Open(Pack12, EPersonalUIPressLook::Ready);
		SB::SetMenuScale(100, TEXT("test"));
		SB::SyncWindowsForTests();
		Scene.Paint();
		DragTo(Id12, FIntPoint(Css(300.f, Step), Css(400.f, Step)));
		const FIntRect P12 = D.Rect(Id12);
		const FIntPoint MenuSize = D.Rect(SB::MainId).Size();
		DragTo(SB::MainId, FIntPoint(P12.Max.X - MenuSize.X - Css(3.f, Step), P12.Min.Y - MenuSize.Y - Css(4.f, Step)));
		const FIntRect M = D.Rect(SB::MainId);
		TestEqual(At + TEXT(": the Shortcut Menu snapped over the pack window, right edges in line"), FIntPoint(M.Max.X, M.Max.Y), FIntPoint(P12.Max.X, P12.Min.Y));
		const TSharedPtr<SPersonalUIPackWindow> W12 = PersonalUIPackWindows::Find(Pack12);
		const TSharedPtr<SPersonalUIShortcutBar> Menu = SPersonalUIShortcutBar::FindIn(PersonalUIWindows::Find(SB::MainId)->GetContent());
		if (TestTrue(At + TEXT(": both windows"), W12.IsValid() && Menu.IsValid()))
		{
			Scene.Paint();
			FString ColumnList;
			int32 Off = 0;
			for (int32 C = 0; C < 12; ++C)
			{
				// The bottom row of the menu (row 1: places 0 to 11) and the pack window's first row.
				const FIntRect A = RectOf(Menu->GetSlot(C)), B = RectOf(W12->GetSlot(C));
				ColumnList += FString::Printf(TEXT("%s%d/%d"), C ? TEXT(" ") : TEXT(""), A.Min.X, B.Min.X);
				Off += A.Min.X == B.Min.X && A.Max.X == B.Max.X ? 0 : 1;
			}
			Summary.Add(At + TEXT(": the twelve columns (menu/pack): ") + ColumnList);
			TestEqual(At + TEXT(": the twelve slots on the same columns (") + ColumnList + TEXT(")"), Off, 0);
		}
		PersonalUIPackWindows::Close(Pack12, TEXT("hidden"));
	}
	FFileHelper::SaveStringToFile(FString::Join(Summary, TEXT("\n")), *(Out / TEXT("Summary.txt")));
	for (const FString& Line : Summary)
	{
		AddInfo(Line);
	}
	return true;
}

// The split box's rules and the split window (stage D5 1b: its own window): Split Stack available or not; the starting quantity;
// the slider and the field; typed numbers; Split into the first empty slot after, the main backpack's, not available with none;
// what is sent, never a join; Enter; a drag with the window open onto each target with that many.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITargetBarSplitTest, "ACE.Personal.UI.TargetBar.Split",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITargetBarSplitTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	using namespace PersonalUITargetBar;
	namespace SW = PersonalUISplitWindow;
	FFixture Fixture(TEXT("Split.json"));
	// The rules alone.
	TestEqual(TEXT("2: starts at 1"), StartQuantity(2), 1);
	TestEqual(TEXT("3: starts at 1"), StartQuantity(3), 1);
	TestEqual(TEXT("50: starts at 25"), StartQuantity(50), 25);
	TestEqual(TEXT("250: starts at 125"), StartQuantity(250), 125);
	TestEqual(TEXT("typed below: 1"), ParseQuantity(TEXT("0"), 50, 25), 1);
	TestEqual(TEXT("typed negative: 1"), ParseQuantity(TEXT("-7"), 50, 25), 1);
	TestEqual(TEXT("typed above: one less than the stack"), ParseQuantity(TEXT("80"), 50, 25), 49);
	TestEqual(TEXT("typed in range"), ParseQuantity(TEXT(" 10 "), 50, 25), 10);
	TestEqual(TEXT("not a number: the last one"), ParseQuantity(TEXT("ten"), 50, 25), 25);
	TestEqual(TEXT("empty: the last one"), ParseQuantity(TEXT(""), 50, 25), 25);
	{
		FPersonalUIBackpackSnapshot S = MakeInventory(2);
		const int32 InMain = S.Packs[0].Items[2].Guid;
		FSplitPlace P = SplitPlace(S, InMain);
		TestTrue(TEXT("the first empty slot after it in its pack"), P.Pack == S.Packs[0].Guid && P.Placement == S.Packs[0].Items.Num());
		const int32 InPack = S.Packs[1].Items[0].Guid;
		P = SplitPlace(S, InPack);
		TestTrue(TEXT("a side pack: in it"), P.Pack == S.Packs[1].Guid && P.Placement == S.Packs[1].Items.Num());
		S.Packs[1].Slots = S.Packs[1].Items.Num();
		P = SplitPlace(S, InPack);
		TestTrue(TEXT("its pack full: the main backpack's first empty slot"), P.Pack == S.Packs[0].Guid && P.Placement == S.Packs[0].Items.Num());
		S.Packs[0].Slots = S.Packs[0].Items.Num();
		TestFalse(TEXT("both full: nowhere"), SplitPlace(S, InPack).IsValid());
	}

	FActionScene A(FIntPoint(1600, 1000), true);
	const int32 Stack = A.ItemAt(Player, 2);
	const int32 Count = FindItem(Current(), Stack).Item->Count;
	auto HasSplit = [&](TArray<int32> Guids)
	{
		return MenuRows(Current(), OpenPacks(), Guids).ContainsByPredicate([](const FMenuRowSpec& Row) { return Row.Row == EMenuRow::SplitStack && Row.bEnabled; });
	};
	TestTrue(TEXT("Split Stack: one stack of 2 or more"), HasSplit({Stack}));
	TestFalse(TEXT("no Split Stack on one item"), HasSplit({A.ItemAt(Player, 0)}));
	TestFalse(TEXT("no Split Stack with several selected"), HasSplit({Stack, A.ItemAt(Player, 0)}));
	TestFalse(TEXT("no Split Stack on a worn item"), HasSplit({int32(0x80003001)}));
	{
		// A stack of 1 has no count.
		FPersonalUIBackpackSnapshot One = A.Server.S;
		One.Packs[0].Items[2].Count = 1;
		TestFalse(TEXT("no Split Stack on a stack of 1"), MenuRows(One, OpenPacks(), {Stack}).ContainsByPredicate([](const FMenuRowSpec& Row) { return Row.Row == EMenuRow::SplitStack; }));
	}
	auto OpenBox = [&]() { return OpenSplitFromMenu(A, A.CenterOfSlot(Player, 2), A.Page->GetHost()); };
	TestTrue(TEXT("Split Stack opens the split window"), OpenBox());
	// Stage D5 1b: the target bar never becomes the box; it shows the stack's name with its count like any other name.
	TestEqual(TEXT("the target bar is not the split box"), Form(), EForm::Bar);
	TestEqual(TEXT("the target bar shows the stack's name with its count"), PersonalUITargetBar::Selection().Name, FindItem(Current(), Stack).Item->Tip);
	TestEqual(TEXT("it starts at half the stack"), SW::Quantity(), Count / 2);
	const TSharedRef<SPersonalUITargetBar> W = SNew(SPersonalUITargetBar).bSplitWindow(true);
	TestEqual(TEXT("the window's form"), W->GetForm(), EForm::Split);
	TestTrue(TEXT("the window's pieces: Split, the close box, the slider, the field"), W->GetSplitButton() && W->GetCloseBox() && W->GetSlider() && W->GetNumber());
	TestEqual(TEXT("the slider shows it"), FMath::RoundToInt(W->GetSlider()->GetValue()), Count / 2);
	TestEqual(TEXT("the field shows it"), W->GetNumber()->GetText().ToString(), FString::FromInt(Count / 2));
	const int32 Builds = W->GetBuilds();
	SW::SetQuantity(4);
	W->Sync();
	TestEqual(TEXT("a new quantity: the slider shows it"), FMath::RoundToInt(W->GetSlider()->GetValue()), 4);
	TestEqual(TEXT("and the field"), W->GetNumber()->GetText().ToString(), FString(TEXT("4")));
	TestEqual(TEXT("a new quantity builds nothing again"), W->GetBuilds(), Builds);
	SW::SetQuantityText(TEXT("999"));
	TestEqual(TEXT("typed above: one less than the stack"), SW::Quantity(), Count - 1);
	SW::SetQuantityText(TEXT("abc"));
	TestEqual(TEXT("not a number: the last one"), SW::Quantity(), Count - 1);
	SW::SetQuantity(3);
	W->Sync();
	TestEqual(TEXT("the slider follows a typed number"), FMath::RoundToInt(W->GetSlider()->GetValue()), 3);

	// Split: one step through the queue, a new stack at the main backpack's end, never joined.
	TestTrue(TEXT("Split is available"), SW::CanSplit() && W->GetSplitButton()->CanAct());
	A.Server.Sent.Reset();
	TestTrue(TEXT("Split"), SW::DoSplit());
	TestTrue(TEXT("the queue runs it"), IsBusy());
	TestFalse(TEXT("the window closes"), SW::IsOpen());
	A.Server.Run();
	TestEqual(TEXT("what is sent"), StepsOf(A.Server.Sent), FString::Printf(TEXT("split 3 of 0x%08X into 0x%08X slot %d"), uint32(Stack), uint32(Player), 38));
	// Enter in the field: the same.
	TestTrue(TEXT("the window again"), OpenBox());
	A.Server.Sent.Reset();
	SW::SetQuantityText(TEXT("2"));
	TestTrue(TEXT("Enter splits"), SW::DoSplit());
	A.Server.Run();
	TestTrue(TEXT("Enter: a split of 2"), A.Server.Sent.Num() == 1 && A.Server.Sent[0].Kind == EStepKind::Split && A.Server.Sent[0].Amount == 2);
	// Not available with no empty slot in the pack or the main backpack.
	{
		TestTrue(TEXT("the window"), OpenBox());
		FPersonalUIBackpackSnapshot Full = A.Server.S;
		Full.Packs[0].Slots = Full.Packs[0].Items.Num();
		PersonalUIBackpack::SetSnapshotForTests(&Full);
		TestFalse(TEXT("no empty slot: Split not available"), SW::CanSplit());
		const TSharedRef<SPersonalUITargetBar> Drawn = SNew(SPersonalUITargetBar).bSplitWindow(true);
		TestFalse(TEXT("and drawn so"), Drawn->GetSplitButton()->CanAct());
		TestFalse(TEXT("and does nothing"), SW::DoSplit());
		A.Server.Show();
		SW::Close(TEXT("test"));
	}

	// A drag with the window open carries that many.
	auto DragWithBox = [&](FIntPoint To, int32 Quantity)
	{
		OpenBox();
		SW::SetQuantity(Quantity);
		A.Server.Sent.Reset();
		A.Scene->Paint();
		BeginDrag(Stack, FVector2D(A.CenterOfSlot(Player, 2)));
		TestEqual(TEXT("the drag carries the window's quantity"), DragAmount(), Quantity);
		DragTo(FVector2D(To));
		DropAt(FVector2D(To));
		TestFalse(TEXT("after the drop the window closes"), SW::IsOpen());
		A.Server.Run();
		return StepsOf(A.Server.Sent);
	};
	const int32 MainCount = Current().Packs[0].Items.Num();
	TestEqual(TEXT("onto an empty slot: a new stack there"), DragWithBox(A.CenterOfSlot(Player, 70), 5), FString::Printf(TEXT("split 5 of 0x%08X into 0x%08X slot %d"), uint32(Stack), uint32(Player), MainCount));
	const int32 OtherStack = A.ItemAt(Player, 3);
	FIntPoint OtherAt = A.CenterOfSlot(Player, 3);
	TestEqual(TEXT("onto a stack of the same kind: that many join it"), DragWithBox(OtherAt, 4), MakeStep(EStepKind::Merge, Stack, OtherStack, 0, 0, 4).Describe());
	const int32 Pack2 = Current().Packs[2].Guid;
	TestEqual(TEXT("onto a pack in the column: a new stack at its end"), DragWithBox(A.CenterOf(A.Page->GetPackSlot(2)), 3),
		FString::Printf(TEXT("split 3 of 0x%08X into 0x%08X slot %d"), uint32(Stack), uint32(Pack2), Current().FindPack(Pack2)->Items.Num()));
	{
		FStep World = MakeStep(EStepKind::World, Stack, 0, 0, 0, 2);
		World.Point = FVector2D(1300, 960);
		TestEqual(TEXT("the world: retail's drop of that many"), DragWithBox(FIntPoint(1300, 960), 2), World.Describe());
	}
	{
		A.Server.RetailRects.Add({FIntRect(1450, 100, 1550, 200), ERetailKind::VendorSell});
		A.EnvCopy = A.Server.Env();
		SetEnvForTests(&A.EnvCopy);
		A.Server.Show();
		FStep Retail = MakeStep(EStepKind::Retail, Stack, 0, 0, 0, 3);
		Retail.Point = FVector2D(1500, 150);
		TestEqual(TEXT("a retail window: retail's drop of that many"), DragWithBox(FIntPoint(1500, 150), 3), Retail.Describe());
	}
	TestEqual(TEXT("onto an equipment place: nothing"), DragWithBox(A.CenterOf(A.Page->GetPlace(FindPlace(TEXT("Head")))), 3), FString());
	return true;
}

// Pictures (-RenderOffscreen): the split window's reference with target_rects.json at every step (strict at 100%); the Split button
// and the close box in their looks; the number's capitals centered. 2026-11-28: the bar's own D5 references (Creature, Player, Name),
// its vial and its name are no longer the target (ACE.Personal.UI.Toolbar.Pictures has the bar in the retail toolbar's layout).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITargetBarPicturesTest, "ACE.Personal.UI.TargetBar.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITargetBarPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUITargetBar;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("TargetPictures.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FString Out = PictureDir() / TEXT("TargetBar");
	TSharedPtr<FJsonObject> Rects;
	{
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/target_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/target_rects.json) are not on this computer: pictures only."));
			Rects.Reset();
		}
	}
	TArray<FString> Summary;
	Summary.Add(TEXT("Picture | step | worst rect (px, piece) | pixels outside the text, the slider's handle and the number: mean, share > 24 | sizes"));
	// The split box's stack: 250 Box of Ten Promissory Notes, 107 split off, as the reference.
	FPersonalUIBackpackSnapshot S = MakeInventory(1);
	FPersonalUIBackpackItem& Notes = S.Packs[0].Items[3];
	Notes.Tip = TEXT("250 Box of Ten Promissory Notes");
	Notes.Count = 250;
	struct FShot
	{
		const TCHAR* Name;
		EForm Form;
		FPersonalUITargetSelection Sel;
	};
	const FShot Shots[] = {
		{TEXT("TargetBar_Split"), EForm::Split, TargetOf(Notes.Guid, TEXT("x"))},
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUIBackpack::SetSnapshotForTests(&S);
		const int32 M = Css(48.f, Step);
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		const bool bRef = Rects && Rects->TryGetObjectField(FString::FromInt(Step), StepObject);
		auto Shoot = [&](const FShot& Shot, TOptional<EPersonalUIPressLook> Look, const FString& FileName, TSharedPtr<SPersonalUITargetBar>& OutBar)
		{
			SetSelectionForTests(Shot.Sel);
			PersonalUISplitWindow::Close(TEXT("test"));
			if (Shot.Form == EForm::Split)
			{
				// Stage D5 1b: the split window (the same pieces and sizes as the D5 split box).
				PersonalUISplitWindow::OpenAt(Notes.Guid, FSlateRect(), FString());
				PersonalUISplitWindow::SetQuantity(107);
			}
			const FIntPoint Bar = SizePx(Shot.Form, Step);
			const FIntPoint Size = Bar + FIntPoint(2 * M, 2 * M);
			SAssignNew(OutBar, SPersonalUITargetBar).ForceLook(Look).bSplitWindow(Shot.Form == EForm::Split);
			const TSharedRef<SWidget> Root = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().Padding(float(M), float(M), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)
				[
					SNew(SPersonalUIScaler)[SNew(SBox).WidthOverride(PersonalUIScale::Units(Bar.X)).HeightOverride(PersonalUIScale::Units(Bar.Y))[OutBar.ToSharedRef()]]
				];
			Render(Root, Size);
			const FPicture P = Render(Root, Size);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, *FileName), P);
			return P;
		};
		for (const FShot& Shot : Shots)
		{
			TSharedPtr<SPersonalUITargetBar> W;
			const FPicture Client = Shoot(Shot, EPersonalUIPressLook::Ready, Shot.Name, W);
			TestEqual(At + TEXT(": ") + Shot.Name + TEXT(" form"), W->GetForm(), Shot.Form);
			const FIntPoint Origin = RectOf(W).Min - FIntPoint(M, M);
			auto Local = [&Origin](const FIntRect& R) { return FIntRect(R.Min - Origin, R.Max - Origin); };
			TArray<TPair<FString, FIntRect>> Pieces = {{TEXT("bar"), Local(RectOf(W))}};
			if (Shot.Form == EForm::Split)
			{
				Pieces.Add({TEXT("split"), Local(RectOf(W->GetSplitButton()))});
				Pieces.Add({TEXT("close"), Local(RectOf(W->GetCloseBox()))});
				Pieces.Add({TEXT("slider"), Local(RectOf(W->GetSlider()))});
				Pieces.Add({TEXT("number"), Local(RectOf(W->GetNumberBox()))});
			}
			else
			{
				Pieces.Add({TEXT("name"), Local(RectOf(W->GetNameBox()))});
			}
			if (PersonalUIWholePicture::Compared(Step))
			{
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Out / FString::Printf(TEXT("%d/%s"), Step, Shot.Name));
			}
			if (PersonalUIWholePicture::At(Step))
			{
				// Plan 48 fixes: no palette rectangles at this step.
				continue;
			}
			FPicture Reference;
			const TSharedPtr<FJsonObject>* RefObject = nullptr;
			if (!bRef || !(*StepObject)->TryGetObjectField(Shot.Name, RefObject) || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Shot.Name), Reference))
			{
				AddInfo(At + TEXT(": no reference for ") + Shot.Name);
				continue;
			}
			SavePng(Out / FString::Printf(TEXT("%d/%s_pair.png"), Step, Shot.Name), Pair(Reference, Client));
			double Worst = 0.0;
			FString WorstPiece;
			for (const TPair<FString, FIntRect>& Piece : Pieces)
			{
				const TArray<FRefRect> R = RefRects(*RefObject, Piece.Key);
				if (!TestTrue(At + TEXT(": the reference has ") + Piece.Key, R.Num() == 1))
				{
					continue;
				}
				const FIntRect& C = Piece.Value;
				const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - R[0].X), FMath::Abs(C.Min.Y - R[0].Y)), FMath::Max(FMath::Abs(C.Width() - R[0].W), FMath::Abs(C.Height() - R[0].H)));
				if (Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Piece.Key;
				}
				const FString Text = FString::Printf(TEXT("%s: %s %s within 2 px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, Shot.Name, *Piece.Key,
					C.Min.X, C.Min.Y, C.Width(), C.Height(), R[0].X, R[0].Y, R[0].W, R[0].H);
				TestTrue(Text, Largest <= 2.0);
			}
			// Pixels, leaving out the text (another font engine; the reference's names are examples), the slider's handle and the
			// number.
			TArray<FIntRect> Skip;
			auto SkipRect = [&](const FIntRect& R, int32 Grow) { Skip.Add(FIntRect(R.Min - FIntPoint(Grow, Grow), R.Max + FIntPoint(Grow, Grow))); };
			if (Shot.Form == EForm::Split)
			{
				const TArray<FRefRect> Name = RefRects(*RefObject, TEXT("name"));
				if (Name.Num())
				{
					Skip.Add(FIntRect(FMath::FloorToInt(Name[0].X) - 2, FMath::FloorToInt(Name[0].Y) - 3, FMath::CeilToInt(Name[0].X + Name[0].W) + 2, FMath::CeilToInt(Name[0].Y + Name[0].H) + 3));
				}
				const FIntRect Split = Local(RectOf(W->GetSplitButton()));
				Skip.Add(FIntRect(Split.Min + FIntPoint(Css(4.f, Step), Css(3.f, Step)), Split.Max - FIntPoint(Css(4.f, Step), Css(3.f, Step))));
				const FIntRect Number = Local(RectOf(W->GetNumberBox()));
				Skip.Add(FIntRect(Number.Min + FIntPoint(Css(3.f, Step), Css(3.f, Step)), Number.Max - FIntPoint(Css(3.f, Step), Css(3.f, Step))));
				SkipRect(Local(RectOf(W->GetSlider())), 0);
			}
			else
			{
				SkipRect(Local(RectOf(W->GetNameBox())), 0);
			}
			double Sum = 0;
			int64 Count = 0, Over = 0;
			for (int32 Y = 0; Y < FMath::Min(Client.H, Reference.H); ++Y)
			{
				for (int32 X = 0; X < FMath::Min(Client.W, Reference.W); ++X)
				{
					if (Skip.ContainsByPredicate([X, Y](const FIntRect& R) { return R.Contains(FIntPoint(X, Y)); }))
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
			Summary.Add(FString::Printf(TEXT("%s | %d | %.2f (%s) | %.2f, %.2f%% | %dx%d, %dx%d"), Shot.Name, Step, Worst, *WorstPiece, Mean, Share * 100.0, Client.W, Client.H, Reference.W, Reference.H));
			AddInfo(Summary.Last());
			TestTrue(At + TEXT(": ") + Shot.Name + TEXT(": the client's size is the reference's"), Client.W == Reference.W && Client.H == Reference.H);
			TestTrue(FString::Printf(TEXT("%s: %s: pixels match the reference (mean %.2f, share > 24 %.2f%%)"), *At, Shot.Name, Mean, Share * 100.0), Mean <= 1.5 && Share <= 0.01);
		}

		// The Split button and the close box in their looks (ready, hover, held; Split also not available).
		for (const EPersonalUIPressLook Look : {EPersonalUIPressLook::Ready, EPersonalUIPressLook::Hover, EPersonalUIPressLook::Held})
		{
			TSharedPtr<SPersonalUITargetBar> W;
			const TCHAR* Names[] = {TEXT("Ready"), TEXT("Hover"), TEXT("Held")};
			Shoot(Shots[0], Look, FString::Printf(TEXT("TargetBar_Split_%s"), Names[uint8(Look)]), W);
			const TCHAR* Want[] = {TEXT("targetbar_split"), TEXT("targetbar_split_hover"), TEXT("targetbar_split_pressed")};
			const TCHAR* WantClose[] = {TEXT("targetbar_close"), TEXT("targetbar_close_hover"), TEXT("targetbar_close_held")};
			TestEqual(At + TEXT(": the Split button's look"), W->GetSplitButton()->GetPieceName(), FName(Want[uint8(Look)]));
			TestEqual(At + TEXT(": the close box's look"), W->GetCloseBox()->GetPieceName(), FName(WantClose[uint8(Look)]));
		}
		{
			FPersonalUIBackpackSnapshot Full = S;
			for (FPersonalUIBackpackPack& Pack : Full.Packs)
			{
				Pack.Slots = Pack.Items.Num();
			}
			PersonalUIBackpack::SetSnapshotForTests(&Full);
			TSharedPtr<SPersonalUITargetBar> W;
			Shoot(Shots[0], EPersonalUIPressLook::Ready, TEXT("TargetBar_Split_Disabled"), W);
			TestEqual(At + TEXT(": Split not available"), W->GetSplitButton()->GetPieceName(), FName(TEXT("targetbar_split_disabled")));
			PersonalUIBackpack::SetSnapshotForTests(&S);
		}
		// Text centering: the number's capitals in the field (the bar's name: ACE.Personal.UI.Toolbar.Pictures).
		{
			TSharedPtr<SPersonalUITargetBar> W;
			const FPicture P = Shoot(Shots[0], EPersonalUIPressLook::Ready, TEXT("TargetBar_NumberCaps"), W);
			const FIntRect Number = RectOf(W->GetNumberBox());
			const double Middle = Number.Min.Y + Number.Height() / 2.0;
			const FCaps Caps = MeasureCaps(P, FIntRect(Number.Min.X + Css(3.f, Step), Number.Min.Y + Css(2.f, Step), Number.Max.X - Css(3.f, Step), Number.Max.Y - Css(2.f, Step)));
			TestTrue(At + FString::Printf(TEXT(": the number centered in its field (off %+.2f px)"), Caps.Middle() - Middle), Caps.bFound && FMath::Abs(Caps.Middle() - Middle) <= 0.6);
			Summary.Add(FString::Printf(TEXT("Number capitals | %d | off %+.2f px"), Step, Caps.Middle() - Middle));
		}
		PersonalUISplitWindow::Close(TEXT("test"));
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Stage D5 1b: the fixes from gvbz's in-game check of stage D.

// The split window's place: 4 css px under the item's slot, its left edge on the slot's; above it with no room under; shifted to
// stay on screen at every edge, at every step. Opened from the page's menu and from a pack window's, drawn over the pack window.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISplitWindowPlaceTest, "ACE.Personal.UI.SplitWindow.Place",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISplitWindowPlaceTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	namespace SW = PersonalUISplitWindow;
	FFixture Fixture(TEXT("SplitPlace.json"));
	TestEqual(TEXT("the D5 split box's size: 294 by 63 css px"), SW::SizePx(100), FIntPoint(294, 63));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		const FIntPoint Screen(Css(1600.f, Step), Css(1000.f, Step));
		const FIntPoint Size = SW::SizePx(Step);
		const int32 Slot = PersonalUISizes::Px(ESize::ItemSlot, Step), Gap = Css(4.f, Step);
		auto SlotAt = [Slot](int32 X, int32 Y) { return FIntRect(X, Y, X + Slot, Y + Slot); };
		FIntRect R = SlotAt(Css(300.f, Step), Css(200.f, Step));
		TestEqual(At + TEXT(": under the slot, 4 css px, its left edge on the slot's"), SW::PlacePx(R, Size, Screen, Step), FIntPoint(R.Min.X, R.Max.Y + Gap));
		R = SlotAt(Css(300.f, Step), Screen.Y - Slot - Css(10.f, Step));
		TestEqual(At + TEXT(": no room under: above it, 4 css px"), SW::PlacePx(R, Size, Screen, Step), FIntPoint(R.Min.X, R.Min.Y - Gap - Size.Y));
		R = SlotAt(Screen.X - Slot, Css(200.f, Step));
		TestEqual(At + TEXT(": at the right edge: shifted left to stay whole"), SW::PlacePx(R, Size, Screen, Step), FIntPoint(Screen.X - Size.X, R.Max.Y + Gap));
		R = SlotAt(-Css(10.f, Step), Css(200.f, Step));
		TestEqual(At + TEXT(": past the left edge: at the edge"), SW::PlacePx(R, Size, Screen, Step).X, 0);
		R = SlotAt(Screen.X - Slot, Screen.Y - Slot);
		TestEqual(At + TEXT(": the bottom right corner: above, shifted left"), SW::PlacePx(R, Size, Screen, Step), FIntPoint(Screen.X - Size.X, R.Min.Y - Gap - Size.Y));
		const FIntPoint Small(Size.X + 10, Size.Y + 10);
		const FIntPoint P = SW::PlacePx(SlotAt(5, 5), Size, Small, Step);
		TestTrue(At + TEXT(": a screen with room for neither: whole on screen"), P.X >= 0 && P.Y >= 0 && P.X + Size.X <= Small.X && P.Y + Size.Y <= Small.Y);
	}

	// From the page's menu: under the stack's slot, over the Backpack window.
	FActionScene A(FIntPoint(1600, 1000), true);
	const int32 Stack = A.ItemAt(Player, 2);
	TestTrue(TEXT("Split Stack on the page opens the window"), OpenSplitFromMenu(A, A.CenterOfSlot(Player, 2), A.Page->GetHost()));
	{
		const FIntRect Slot = RectOf(A.Page->GetBlockSlot(Player, 2));
		const FSlateRect R = SW::RectAbsolute();
		TestTrue(FString::Printf(TEXT("under the page's slot (slot %d,%d to %d,%d; window %.0f,%.0f)"), Slot.Min.X, Slot.Min.Y, Slot.Max.X, Slot.Max.Y, R.Left, R.Top),
			FMath::IsNearlyEqual(R.Left, float(Slot.Min.X)) && FMath::IsNearlyEqual(R.Top, float(Slot.Max.Y + 4)));
		TestEqual(TEXT("over the Backpack window"), SW::WindowId(), A.Id);
		A.Scene->Paint();
		TestTrue(TEXT("drawn where it is placed"), RectOf(SW::Widget()) == FIntRect(FMath::RoundToInt(R.Left), FMath::RoundToInt(R.Top), FMath::RoundToInt(R.Right), FMath::RoundToInt(R.Bottom)));
		const SWidget* Box = SW::Widget().Get();
		TestTrue(TEXT("a press there is the window's (over the Backpack window)"), A.Scene->PathAt(FIntPoint(FMath::RoundToInt(R.Left) + 10, FMath::RoundToInt(R.Top) + 10)).ContainsByPredicate(
			[Box](const FWidgetAndPointer& Each) { return &Each.Widget.Get() == Box; }));
	}
	SW::Close(TEXT("test"));
	// From a pack window: under its slot, drawn over the pack window.
	const int32 PackGuid = Current().Packs[1].Guid;
	SetPackOpen(PackGuid, false);
	A.Server.S.Packs[1].Items[0].Count = 50;
	A.Server.S.Packs[1].Items[0].MaxStack = 100;
	A.Server.Show();
	const TSharedPtr<SPersonalUIPackWindow> W = OpenPackWindow(A, PackGuid, FIntPoint(900, 300));
	if (TestTrue(TEXT("a pack window"), W.IsValid()))
	{
		const int32 InPack = A.ItemAt(PackGuid, 0);
		TestTrue(TEXT("Split Stack in a pack window opens the window"), OpenSplitFromMenu(A, CenterOfWindowSlot(A, W, 0), W->GetHost()) && SW::Stack() == InPack);
		const FIntRect Slot = RectOf(W->GetSlot(0));
		const FSlateRect R = SW::RectAbsolute();
		TestTrue(TEXT("under the pack window's slot"), FMath::IsNearlyEqual(R.Left, float(Slot.Min.X)) && FMath::IsNearlyEqual(R.Top, float(Slot.Max.Y + 4)));
		TestEqual(TEXT("over the pack window"), SW::WindowId(), PersonalUIPackWindows::IdFor(PackGuid));
		A.Scene->Paint();
		// The window covers the pack window's second row: a press there is the split window's, not the pack window's slot.
		const FIntPoint Inside(FMath::RoundToInt(R.Left) + 30, FMath::RoundToInt(R.Top) + 20);
		TestTrue(TEXT("the split window is over the pack window there"), RectOf(W->GetGrid()).Contains(Inside));
		const TArray<FWidgetAndPointer> Path = A.Scene->PathAt(Inside);
		const SWidget* Box = SW::Widget().Get();
		const SWidget* Under = W->GetSlot(8).Get();
		TestTrue(TEXT("and a press there is the split window's"), Path.Num() && Path.ContainsByPredicate([Box](const FWidgetAndPointer& Each) { return &Each.Widget.Get() == Box; })
			&& !Path.ContainsByPredicate([Under](const FWidgetAndPointer& Each) { return &Each.Widget.Get() == Under; }));
		SW::Close(TEXT("test"));
		// Near the bottom right of the screen: above the slot, shifted left.
		PersonalUIWindows::Desk().MoveTo(PersonalUIPackWindows::IdFor(PackGuid), FIntPoint(1600 - 100, 1000 - 120));
		A.Scene->Paint();
		// The last slot (the bottom right of a window kept on screen at the corner): no room under it, nor right of it.
		A.Server.S.Packs[1].Items[0].Count = 1;
		while (A.Server.S.Packs[1].Items.Num() < 24)
		{
			A.Server.S.Packs[1].Items.Add(Item(0x80005000 + A.Server.S.Packs[1].Items.Num(), TEXT("Gem")));
		}
		A.Server.S.Packs[1].Items[23].Count = 40;
		A.Server.S.Packs[1].Items[23].MaxStack = 100;
		A.Server.Show();
		A.Scene->Paint();
		TestTrue(TEXT("the window again, at the last slot near the screen's corner"), OpenSplitFromMenu(A, CenterOfWindowSlot(A, W, 23), W->GetHost()));
		const FIntRect Corner = RectOf(W->GetSlot(23));
		const FSlateRect C = SW::RectAbsolute();
		TestTrue(FString::Printf(TEXT("above the slot, shifted left, whole on screen (%.0f,%.0f to %.0f,%.0f; slot %d,%d)"), C.Left, C.Top, C.Right, C.Bottom, Corner.Min.X, Corner.Min.Y),
			Corner.Max.Y + 4 + 63 > 1000 && FMath::IsNearlyEqual(C.Bottom, float(Corner.Min.Y - 4)) && FMath::IsNearlyEqual(C.Right, 1600.f) && C.Left < float(Corner.Min.X));
	}
	return true;
}

// Every way of closing the split window, and Escape's order: Split (TargetBar.Split), the close box, Escape (after a menu and a
// drag, before the selection), a press outside it (not inside it, not on its own stack until that is a click), another item
// selected, the stack leaving, and the window under it moving, scrolling, closing or being pinned. Closing splits nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISplitWindowCloseTest, "ACE.Personal.UI.SplitWindow.Close",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISplitWindowCloseTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	namespace SW = PersonalUISplitWindow;
	FFixture Fixture(TEXT("SplitClose.json"));
	FActionScene A(FIntPoint(1600, 1000), true);
	// Every block open: the page's list has rows to scroll.
	for (const FPersonalUIBackpackPack& Pack : Current().Packs)
	{
		SetPackOpen(Pack.Guid, true);
	}
	A.Scene->Paint();
	A.Scene->Paint();
	const int32 Stack = A.ItemAt(Player, 2);
	auto OpenBox = [&]() { return OpenSplitFromMenu(A, A.CenterOfSlot(Player, 2), A.Page->GetHost()); };
	auto Reason = [] { return SW::LastCloseReason(); };
	A.Server.Sent.Reset();

	TestTrue(TEXT("open"), OpenBox());
	SW::Widget()->GetCloseBox()->Click();
	TestTrue(TEXT("the close box closes it"), !SW::IsOpen() && Reason() == TEXT("close box"));

	// A press outside it closes it; inside it, or on its own stack's slot, it stays; a click on the stack closes it.
	TestTrue(TEXT("open"), OpenBox());
	const FSlateRect R = SW::RectAbsolute();
	PersonalUIControls::HandlePressAt(FVector2D(R.Left + 20.f, R.Top + 20.f));
	TestTrue(TEXT("a press inside it: it stays"), SW::IsOpen());
	PersonalUIControls::HandlePressAt(FVector2D(A.CenterOfSlot(Player, 2)));
	TestTrue(TEXT("a press on its own stack: it stays (a drag carries the quantity)"), SW::IsOpen());
	A.Scene->Click(A.CenterOfSlot(Player, 2));
	TestTrue(TEXT("a click on its own stack: it closes"), !SW::IsOpen() && Reason() == TEXT("a click outside it"));
	TestTrue(TEXT("open"), OpenBox());
	PersonalUIControls::HandlePressAt(FVector2D(1500.0, 950.0));
	TestTrue(TEXT("a press outside it closes it"), !SW::IsOpen() && Reason() == TEXT("a press outside it"));

	// Another item selected; the stack leaving.
	TestTrue(TEXT("open"), OpenBox());
	A.Server.Env().SelectObject(A.ItemAt(Player, 0));
	{
		FPersonalUITargetSelection Other;
		Other.bValid = true;
		Other.Guid = A.ItemAt(Player, 0);
		PersonalUITargetBar::SetSelectionForTests(Other);
	}
	SW::Tick();
	TestTrue(TEXT("another item selected closes it"), !SW::IsOpen() && Reason() == TEXT("another selection"));
	TestTrue(TEXT("open"), OpenBox());
	{
		FPersonalUIBackpackSnapshot Gone = A.Server.S;
		Gone.Packs[0].Items.RemoveAll([Stack](const FPersonalUIBackpackItem& It) { return It.Guid == Stack; });
		PersonalUIBackpack::SetSnapshotForTests(&Gone);
		SW::Tick();
		TestTrue(TEXT("the stack leaving closes it"), !SW::IsOpen() && Reason() == TEXT("the stack left"));
		A.Server.Show();
		A.Scene->Paint();
	}

	// The window under it moves or scrolls.
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	TestTrue(TEXT("open"), OpenBox());
	SW::Tick();
	TestTrue(TEXT("nothing moved: it stays"), SW::IsOpen());
	D.MoveTo(A.Id, FIntPoint(140, 60));
	A.Scene->Paint();
	SW::Tick();
	TestTrue(TEXT("the Backpack window moved: it closes"), !SW::IsOpen() && Reason() == TEXT("the window under it moved or scrolled"));
	D.MoveTo(A.Id, FIntPoint(100, 60));
	A.Scene->Paint();
	TestTrue(TEXT("open"), OpenBox());
	if (TestTrue(TEXT("the page's list scrolls"), A.Page->GetScrollBox()->MaxOffsetPx() > 0.f))
	{
		A.Page->GetScrollBox()->SetOffsetPx(42.f);
		A.Scene->Paint();
		SW::Tick();
		TestTrue(TEXT("the list scrolled: it closes"), !SW::IsOpen() && Reason() == TEXT("the window under it moved or scrolled"));
		A.Page->GetScrollBox()->SetOffsetPx(0.f);
		A.Scene->Paint();
	}

	// The pack window under it closes (2026-11-30: it cannot be pinned any more).
	const int32 PackGuid = Current().Packs[1].Guid;
	A.Server.S.Packs[1].Items[0].Count = 50;
	A.Server.S.Packs[1].Items[0].MaxStack = 100;
	A.Server.Show();
	const TSharedPtr<SPersonalUIPackWindow> W = OpenPackWindow(A, PackGuid, FIntPoint(900, 300));
	if (TestTrue(TEXT("a pack window"), W.IsValid()))
	{
		const FString Id = PersonalUIPackWindows::IdFor(PackGuid);
		TestTrue(TEXT("open over the pack window"), OpenSplitFromMenu(A, CenterOfWindowSlot(A, W, 0), W->GetHost()));
		PersonalUIWindows::SetPinned(Id, true);
		A.Scene->Paint();
		SW::Tick();
		TestTrue(TEXT("a pack window cannot be pinned: the split window stays"), SW::IsOpen() && !PersonalUIWindows::Desk().IsPinned(Id));
		PersonalUIPackWindows::Close(PackGuid, TEXT("close"));
		A.Scene->Paint();
		SW::Tick();
		TestTrue(TEXT("the pack window closed: it closes"), !SW::IsOpen() && Reason() == TEXT("the window under it closed"));
	}
	TestEqual(TEXT("closing split nothing"), A.Server.Sent.Num(), 0);

	// Escape: an open menu first, then a drag, then the split window, then the selection.
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	TickActions();
	TestTrue(TEXT("open"), OpenBox());
	A.Scene->Click(A.CenterOfSlot(Player, 2), EKeys::RightMouseButton);
	TestTrue(TEXT("a menu open"), A.Page->GetMenu().IsValid());
	FPersonalNewInterface::HandleEscape(false);
	TestTrue(TEXT("Escape: the menu first"), !A.Page->GetMenu().IsValid() && SW::IsOpen());
	BeginDrag(Stack, FVector2D(A.CenterOfSlot(Player, 2)));
	FPersonalNewInterface::HandleEscape(false);
	TestTrue(TEXT("Escape: then the drag"), !IsDragging() && SW::IsOpen());
	FPersonalNewInterface::HandleEscape(false);
	TestTrue(TEXT("Escape: then the split window"), !SW::IsOpen() && Reason() == TEXT("escape") && PersonalUIBackpack::Selection().Num() == 1);
	FPersonalNewInterface::HandleEscape(false);
	TestTrue(TEXT("Escape: then the selection"), PersonalUIBackpack::Selection().IsEmpty());
	return true;
}

// Stage D5 1b, point 6: the split slider is pressed, dragged and let go: the thumb is held all along and the quantity follows,
// because nothing is built again (D5 built the box again on every value, so the slider under the mouse was a new one).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISplitWindowSliderTest, "ACE.Personal.UI.SplitWindow.Slider",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISplitWindowSliderTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	namespace SW = PersonalUISplitWindow;
	using ELook = EPersonalUIPressLook;
	FFixture Fixture(TEXT("SplitSlider.json"));
	FActionScene A(FIntPoint(1600, 1000), true);
	const int32 Stack = A.ItemAt(Player, 3);
	const int32 Count = FindItem(Current(), Stack).Item->Count;
	if (!TestTrue(TEXT("open"), OpenSplitFromMenu(A, A.CenterOfSlot(Player, 3), A.Page->GetHost())))
	{
		return true;
	}
	A.Scene->Paint();
	const TSharedPtr<SPersonalUITargetBar> W = SW::Widget();
	const TSharedPtr<SPersonalUISlider> Slider = W->GetSlider();
	const int32 Builds = W->GetBuilds();
	const FGeometry G = Slider->GetPaintSpaceGeometry();
	const FIntRect Track = RectOf(Slider);
	auto At = [&](float Share) { return FHitScene::Event(FIntPoint(Track.Min.X + FMath::RoundToInt(Share * Track.Width()), Track.Min.Y + Track.Height() / 2), EKeys::LeftMouseButton); };
	// The press: the thumb jumps there and is held.
	Slider->OnMouseEnter(G, At(0.8f));
	Slider->OnMouseButtonDown(G, At(0.8f));
	const int32 Pressed = SW::Quantity();
	TestTrue(FString::Printf(TEXT("a press on the track: the quantity jumps there (%d of %d)"), Pressed, Count), Pressed > Count / 2);
	A.Scene->Paint();
	TestTrue(TEXT("after a frame the same slider (nothing built again)"), W->GetSlider() == Slider && W->GetBuilds() == Builds);
	TestTrue(TEXT("and its thumb is still held"), Slider->GetSliderLook() == ELook::Held);
	// The drag: the quantity follows the thumb, frame after frame.
	int32 Last = Pressed;
	bool bFollowed = true;
	for (const float Share : {0.6f, 0.4f, 0.25f, 0.1f})
	{
		Slider->OnMouseMove(G, At(Share));
		A.Scene->Paint();
		bFollowed &= SW::Quantity() < Last && FMath::RoundToInt(Slider->GetValue()) == SW::Quantity() && W->GetSlider() == Slider;
		Last = SW::Quantity();
	}
	TestTrue(FString::Printf(TEXT("dragged: the quantity followed down to %d"), Last), bFollowed);
	TestEqual(TEXT("the field shows it"), W->GetNumber()->GetText().ToString(), FString::FromInt(Last));
	Slider->OnMouseMove(G, At(-1.f));
	TestEqual(TEXT("dragged past the left end: 1"), SW::Quantity(), 1);
	Slider->OnMouseMove(G, At(0.5f));
	const int32 Middle = SW::Quantity();
	// The release: the thumb is let go, the quantity stays.
	Slider->OnMouseButtonUp(G, At(0.5f));
	A.Scene->Paint();
	TestTrue(TEXT("let go: ready again, the quantity stays"), Slider->GetSliderLook() != ELook::Held && SW::Quantity() == Middle);
	TestEqual(TEXT("nothing was built again during the drag"), W->GetBuilds(), Builds);
	TestTrue(TEXT("the window stayed open"), SW::IsOpen());
	return true;
}

// Stage D5 1b, points 3 and 4: the target bar shows only what is selected. A click on an empty slot, Escape, Ctrl taking the
// last item out, and a click on a pack of the column clear the selection, and the client's selected object follows (the bar
// hides). A creature selected in the world stays. A click on a pack still opens or closes its block.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITargetBarSelectionTest, "ACE.Personal.UI.TargetBar.Selection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITargetBarSelectionTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	using PersonalUITargetBar::EForm;
	FFixture Fixture(TEXT("TargetSelection.json"));
	FActionScene A;
	const int32 I0 = A.ItemAt(Player, 0), I1 = A.ItemAt(Player, 1);
	A.Scene->Click(A.CenterOfSlot(Player, 0));
	TestTrue(TEXT("a click on an item: selected, the bar shows it"), Selection().IsSelected(I0) && A.Server.ClientSelected == I0 && PersonalUITargetBar::Selection().bValid);
	A.Scene->Click(A.CenterOfSlot(Player, 60));
	TestTrue(TEXT("a click on an empty slot: nothing selected, the bar shows no name"), Selection().IsEmpty() && A.Server.ClientSelected == 0 && !PersonalUITargetBar::Selection().bValid);
	// Escape.
	A.Scene->Click(A.CenterOfSlot(Player, 0));
	{
		FPersonalNewInterface::SetActive(true);
		ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
		TickActions();
		FPersonalNewInterface::HandleEscape(false);
	}
	TestTrue(TEXT("Escape clears the selection: the bar shows no name"), Selection().IsEmpty() && !PersonalUITargetBar::Selection().bValid);
	// Ctrl: taking the client's selected item out selects the last one left; taking the last out selects nothing.
	A.Scene->Click(A.CenterOfSlot(Player, 0));
	ItemClicked(I1, true, false);
	TestEqual(TEXT("Ctrl adds: the client keeps the first"), A.Server.ClientSelected, I0);
	ItemClicked(I0, true, false);
	TestEqual(TEXT("Ctrl takes the client's item out: the client selects the one left"), A.Server.ClientSelected, I1);
	ItemClicked(I1, true, false);
	TestTrue(TEXT("Ctrl takes the last out: nothing, the bar shows no name"), Selection().IsEmpty() && A.Server.ClientSelected == 0 && !PersonalUITargetBar::Selection().bValid);
	// A creature selected in the world is not the Backpack's: it stays.
	A.Server.ClientSelected = Npc;
	{
		FPersonalUITargetSelection Sel;
		Sel.bValid = true;
		Sel.Guid = Npc;
		Sel.Name = TEXT("Woodsman");
		PersonalUITargetBar::SetSelectionForTests(Sel);
	}
	EmptyClicked();
	TestTrue(TEXT("a creature selected in the world stays selected"), A.Server.ClientSelected == Npc && PersonalUITargetBar::Selection().bValid);
	// Point 4: a click on a pack of the column clears the selection and opens or closes its block.
	const int32 Sack = Current().Packs[1].Guid;
	A.Scene->Click(A.CenterOfSlot(Player, 0));
	TestFalse(TEXT("the Sack's block closed"), A.Page->GetBlocks().Contains(Sack));
	A.Scene->Click(A.CenterOf(A.Page->GetPackSlot(1)));
	TestTrue(TEXT("a click on a pack: the selection cleared, the bar shows no name"), Selection().IsEmpty() && A.Server.ClientSelected == 0 && !PersonalUITargetBar::Selection().bValid);
	TestTrue(TEXT("and its block opens"), A.Page->GetBlocks().Contains(Sack));
	A.Scene->Click(A.CenterOfSlot(Player, 0));
	A.Scene->Click(A.CenterOf(A.Page->GetPackSlot(1)));
	TestTrue(TEXT("again: cleared, and its block closes"), Selection().IsEmpty() && !A.Page->GetBlocks().Contains(Sack));
	A.Scene->Click(A.CenterOfSlot(Player, 0));
	A.Scene->Click(A.CenterOf(A.Page->GetPackSlot(0)));
	TestTrue(TEXT("a click on the main backpack clears it too"), Selection().IsEmpty());
	return true;
}

// Stage D5 1b, point 1: a focus keeps its place in the packs column, its name alone as its tooltip; it opens no block and no pack
// window, keeps no open state, takes no drop (no outline), is left out of Move to Pack, and using it opens nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackFociTest, "ACE.Personal.UI.Backpack.Foci",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackFociTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("Foci.json"));
	// How the client tells them apart: a pack is ItemType Container with its ItemsCapacity; a focus neither (Foci of Strife: ItemType 128).
	TestTrue(TEXT("Foci of Strife (ItemType Misc, no ItemsCapacity): a focus"), IsFocus(128, 0));
	TestFalse(TEXT("a pack (ItemType Container, 24 slots): not a focus"), IsFocus(512, 24));
	TestFalse(TEXT("a container with no capacity sent: not a focus"), IsFocus(512, 0));
	TestFalse(TEXT("anything with item slots: not a focus"), IsFocus(128, 24));
	FActionScene A;
	FPersonalUIBackpackPack& F = A.Server.S.Packs[3];
	F.bFocus = true;
	F.Name = F.DefaultName = TEXT("Foci of Strife");
	F.Slots = 0;
	F.Items.Reset();
	const int32 Focus = F.Guid;
	A.Server.Show();
	A.Scene->Paint();
	TestEqual(TEXT("its tooltip: its name alone"), PackTip(*Current().FindPack(Focus)), FString(TEXT("Foci of Strife")));
	TestEqual(TEXT("it keeps its place in the column"), A.Page->NumPackSlots(), Current().Packs.Num());
	TestEqual(TEXT("the column's tooltip there"), A.Page->TipFor(A.Page->GetPackSlot(3)), FString(TEXT("Foci of Strife")));
	A.Scene->Click(A.CenterOf(A.Page->GetPackSlot(3)));
	TestFalse(TEXT("a click opens no block"), A.Page->GetBlocks().Contains(Focus) || OpenPacks().IsOpen(*Current().FindPack(Focus)));
	SetPackOpen(Focus, true);
	TestFalse(TEXT("nor anything else: no open state"), A.Page->GetBlocks().Contains(Focus) || OpenPacks().IsOpen(*Current().FindPack(Focus)));
	TestFalse(TEXT("no pack window"), PersonalUIPackWindows::Open(Focus) || PersonalUIPackWindows::IsOpen(Focus));
	{
		const TArray<FMenuRowSpec> Rows = MenuRows(Current(), OpenPacks(), {A.ItemAt(Player, 0)});
		const FMenuRowSpec* Move = Rows.FindByPredicate([](const FMenuRowSpec& Row) { return Row.Row == EMenuRow::MoveToPack; });
		TestTrue(TEXT("left out of Move to Pack"), Move && !Move->Packs.ContainsByPredicate([Focus](const TPair<int32, FString>& P) { return P.Key == Focus; }) && Move->Packs.Num() == Current().Packs.Num() - 1);
	}
	// Nothing can be dropped on it: no dashed outline, nothing sent.
	A.Server.Sent.Reset();
	const int32 Item = A.ItemAt(Player, 0);
	A.Scene->Click(A.CenterOfSlot(Player, 0));
	BeginDrag(Item, FVector2D(A.CenterOfSlot(Player, 0)));
	DragTo(FVector2D(A.CenterOf(A.Page->GetPackSlot(3))));
	A.Scene->Paint();
	TestTrue(TEXT("dragged over it: no outline"), DragTarget().Kind == EDropKind::None && A.Page->GetPackSlot(3)->GetOutlineName() != FName(TEXT("slot_drop")));
	DropAt(FVector2D(A.CenterOf(A.Page->GetPackSlot(3))));
	A.Server.Run();
	TestEqual(TEXT("dropped on it: nothing"), A.Server.Sent.Num(), 0);
	{
		FDropTarget OnFocus;
		OnFocus.Kind = EDropKind::Pack;
		OnFocus.Pack = Focus;
		OnFocus.Slot = 3;
		TestEqual(TEXT("retail's drag onto it: nothing"), PlanFromRetail(Current(), 0x7000AAAA, 1, OnFocus, FItemFacts()).Steps.Num(), 0);
		TestEqual(TEXT("a split part onto it: nothing"), PlanDrop(Current(), {A.ItemAt(Player, 2)}, OnFocus, FItemFacts(), 3).Steps.Num(), 0);
		FDropTarget Slot;
		Slot.Kind = EDropKind::PackSlot;
		Slot.Pack = Player;
		Slot.Slot = 50;
		TestEqual(TEXT("the focus dragged onto an item slot: nothing"), PlanPackDrop(Current(), OpenPacks(), Focus, Slot, FItemFacts()).Kind, EPackDrop::None);
	}
	// Using it opens no block.
	OpenUsedPack(Focus);
	TestFalse(TEXT("using it opens no block"), A.Page->GetBlocks().Contains(Focus));
	return true;
}

// Stage D5 1b, point 2: a pack (or a focus) dragged onto another place of the packs column moves there and the others shift; the
// place under the pointer has the drop outline; its own place: nothing; an empty place: last; the main backpack does not move
// and is no target. Its block, pack window, name and protection stay with it. D4's drops stay.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackPackOrderTest, "ACE.Personal.UI.Backpack.PackOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackPackOrderTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("PackOrder.json"));
	{
		// The plan alone (5 side packs; places 1 to 6, the main backpack first, then 2 empty places).
		FPersonalUIBackpackSnapshot S = MakeActionInventory();
		S.PackPlaces = 7;
		const FOpenPacks State;
		auto Place = [](int32 Guid, int32 PlaceIndex) { FDropTarget T; T.Kind = EDropKind::Pack; T.Pack = Guid; T.Slot = PlaceIndex; return T; };
		const int32 First = S.Packs[1].Guid;
		FPackDropPlan P = PlanPackDrop(S, State, First, Place(S.Packs[3].Guid, 3), FItemFacts());
		TestTrue(TEXT("onto the third pack's place: moves there (side place 3)"), P.Kind == EPackDrop::Order && P.Plan.Steps.Num() == 1 && P.Plan.Steps[0].Kind == EStepKind::PackOrder
			&& P.Plan.Steps[0].Item == First && P.Plan.Steps[0].Target == Player && P.Plan.Steps[0].Placement == 2);
		TestEqual(TEXT("onto its own place: nothing"), PlanPackDrop(S, State, First, Place(First, 1), FItemFacts()).Kind, EPackDrop::None);
		P = PlanPackDrop(S, State, First, Place(0, 7), FItemFacts());
		TestTrue(TEXT("onto an empty place: last"), P.Kind == EPackDrop::Order && P.Plan.Steps[0].Placement == 4);
		TestEqual(TEXT("onto the main backpack's place: nothing"), PlanPackDrop(S, State, First, Place(Player, 0), FItemFacts()).Kind, EPackDrop::None);
		TestEqual(TEXT("the main backpack does not move"), PlanPackDrop(S, State, Player, Place(First, 1), FItemFacts()).Kind, EPackDrop::None);
		P = PlanPackDrop(S, State, S.Packs[5].Guid, Place(First, 1), FItemFacts());
		TestTrue(TEXT("the last onto the first's place: first"), P.Kind == EPackDrop::Order && P.Plan.Steps[0].Placement == 0);
		S.Packs[2].bFocus = true;
		S.Packs[2].Slots = 0;
		S.Packs[2].Items.Reset();
		P = PlanPackDrop(S, State, S.Packs[2].Guid, Place(S.Packs[4].Guid, 4), FItemFacts());
		TestTrue(TEXT("a focus moves in the column too"), P.Kind == EPackDrop::Order && P.Plan.Steps[0].Placement == 3);
		// D4 stays: onto an item slot its contents move; items onto a pack of the column go into it.
		FDropTarget Slot;
		Slot.Kind = EDropKind::PackSlot;
		Slot.Pack = Player;
		Slot.Slot = 40;
		TestEqual(TEXT("D4: a pack onto an item slot: its contents"), PlanPackDrop(S, State, First, Slot, FItemFacts()).Kind, EPackDrop::Contents);
		const FDropPlan Into = PlanDrop(S, {S.Packs[0].Items[0].Guid}, Place(S.Packs[3].Guid, 3), FItemFacts());
		TestTrue(TEXT("D4: an item onto a pack of the column goes into it"), Into.Steps.Num() == 1 && Into.Steps[0].Kind == EStepKind::Move && Into.Steps[0].Target == S.Packs[3].Guid);
		TestEqual(TEXT("an item onto an empty place: nothing"), PlanDrop(S, {S.Packs[0].Items[0].Guid}, Place(0, 7), FItemFacts()).Steps.Num(), 0);
	}

	FActionScene A;
	A.Server.S.PackPlaces = 7;
	A.Server.Show();
	A.Scene->Paint();
	const int32 Sack = Current().Packs[1].Guid, Second = Current().Packs[2].Guid, Third = Current().Packs[3].Guid;
	// Its block, pack window, name and protection.
	SetPackOpen(Sack, true);
	RenamePack(Sack, TEXT("Loot"));
	SetPackProtected(Sack, true);
	const TSharedPtr<SPersonalUIPackWindow> W = OpenPackWindow(A, Sack, FIntPoint(1100, 500));
	A.Scene->Paint();
	A.Server.Sent.Reset();
	TestTrue(TEXT("the main backpack is not dragged"), !BeginPackDrag(Player, FVector2D(A.CenterOf(A.Page->GetColumnPlace(0)))));
	TestTrue(TEXT("a pack is dragged"), BeginPackDrag(Sack, FVector2D(A.CenterOf(A.Page->GetColumnPlace(1)))));
	DragTo(FVector2D(A.CenterOf(A.Page->GetColumnPlace(1))));
	A.Scene->Paint();
	TestTrue(TEXT("over its own place: no outline"), DragTarget().Kind == EDropKind::None);
	DragTo(FVector2D(A.CenterOf(A.Page->GetColumnPlace(0))));
	TestTrue(TEXT("over the main backpack: no outline"), DragTarget().Kind == EDropKind::None);
	DragTo(FVector2D(A.CenterOf(A.Page->GetColumnPlace(3))));
	A.Scene->Paint();
	TestTrue(TEXT("over the third pack's place: the drop outline there"), DragTarget().Kind == EDropKind::Pack && DragTarget().Slot == 3
		&& A.Page->GetColumnPlace(3)->GetOutlineName() == FName(TEXT("slot_drop")));
	DropAt(FVector2D(A.CenterOf(A.Page->GetColumnPlace(3))));
	A.Server.Run();
	A.Scene->Paint();
	TestEqual(TEXT("what is sent: the pack to side place 3"), StepsOf(A.Server.Sent), MakeStep(EStepKind::PackOrder, Sack, Player, 2).Describe());
	TestTrue(TEXT("it is in that place; the others shifted"), Current().Packs[1].Guid == Second && Current().Packs[2].Guid == Third && Current().Packs[3].Guid == Sack);
	TestTrue(TEXT("its block stays open"), OpenPacks().IsOpen(*Current().FindPack(Sack)) && A.Page->GetBlocks().Contains(Sack));
	TestTrue(TEXT("its name stays"), Current().FindPack(Sack)->Name == TEXT("Loot"));
	TestTrue(TEXT("its protection stays"), IsPackProtected(Sack));
	TestTrue(TEXT("its pack window stays"), PersonalUIPackWindows::IsOpen(Sack) && W.IsValid() && W->GetName() == TEXT("Loot"));
	TestEqual(TEXT("the page's blocks in the column's new order"), A.Page->GetBlocks(), TArray<int32>({Player, Sack}));
	// Onto an empty place: last.
	A.Server.Sent.Reset();
	BeginPackDrag(Second, FVector2D(A.CenterOf(A.Page->GetColumnPlace(1))));
	DragTo(FVector2D(A.CenterOf(A.Page->GetColumnPlace(6))));
	A.Scene->Paint();
	TestTrue(TEXT("over an empty place: the drop outline there"), DragTarget().Kind == EDropKind::Pack && DragTarget().Slot == 6 && A.Page->GetColumnPlace(6)->GetOutlineName() == FName(TEXT("slot_drop")));
	DropAt(FVector2D(A.CenterOf(A.Page->GetColumnPlace(6))));
	A.Server.Run();
	TestTrue(TEXT("onto an empty place: it goes last"), Current().Packs.Last().Guid == Second && StepsOf(A.Server.Sent) == MakeStep(EStepKind::PackOrder, Second, Player, 4).Describe());
	// Onto its own place: nothing.
	A.Server.Sent.Reset();
	BeginPackDrag(Sack, FVector2D(A.CenterOf(A.Page->GetColumnPlace(2))));
	DropAt(FVector2D(A.CenterOf(A.Page->GetColumnPlace(2))));
	A.Server.Run();
	TestEqual(TEXT("onto its own place: nothing"), A.Server.Sent.Num(), 0);
	PersonalUIPackWindows::HideAll();
	return true;
}

// Stage D5 1b, point 10: one item dragged from the page or a pack window onto an Action Deck slot is taken by the deck, as retail's
// drag (nothing else is done); a pack of the column too; the split window's stack too (the window closes); several items are not.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackActionDeckTest, "ACE.Personal.UI.Backpack.ActionDeck",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackActionDeckTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("ActionDeck.json"));
	FActionScene A(FIntPoint(1600, 1000), true);
	// As in the game: the deck is a plugin window (the new interface's own drop finds nothing there).
	A.Server.OtherWindow = A.Server.DeckSlot;
	A.EnvCopy = A.Server.Env();
	SetEnvForTests(&A.EnvCopy);
	A.Server.Show();
	A.Scene->Paint();
	const FIntPoint Deck = A.Server.DeckSlot.Min + FIntPoint(20, 20);
	const int32 Item = A.ItemAt(Player, 0);
	A.Server.Sent.Reset();
	A.Scene->Click(A.CenterOfSlot(Player, 0));
	A.Drag(Item, A.CenterOfSlot(Player, 0), Deck);
	A.Server.Run();
	TestTrue(TEXT("one item from the page onto a deck slot: the deck takes it"), A.Server.DeckBound == TArray<int32>({Item}) && A.Server.Sent.Num() == 0);
	const int32 Sack = Current().Packs[1].Guid;
	const TSharedPtr<SPersonalUIPackWindow> W = OpenPackWindow(A, Sack, FIntPoint(900, 300));
	if (TestTrue(TEXT("a pack window"), W.IsValid()))
	{
		const int32 InPack = A.ItemAt(Sack, 0);
		A.Scene->Click(CenterOfWindowSlot(A, W, 0));
		A.Drag(InPack, CenterOfWindowSlot(A, W, 0), Deck);
		TestTrue(TEXT("one item from a pack window onto a deck slot: the deck takes it"), A.Server.DeckBound.Last() == InPack && A.Server.Sent.Num() == 0);
	}
	BeginPackDrag(Sack, FVector2D(A.CenterOf(A.Page->GetPackSlot(1))));
	DropAt(FVector2D(Deck));
	TestEqual(TEXT("a pack of the column onto a deck slot: the deck takes it, as from retail"), A.Server.DeckBound.Last(), Sack);
	// The split window's stack: bound, and the window closes.
	const int32 Stack = A.ItemAt(Player, 2);
	if (TestTrue(TEXT("the split window"), OpenSplitFromMenu(A, A.CenterOfSlot(Player, 2), A.Page->GetHost())))
	{
		BeginDrag(Stack, FVector2D(A.CenterOfSlot(Player, 2)));
		DropAt(FVector2D(Deck));
		TestTrue(TEXT("the split window's stack onto the deck: taken, the window closes"), A.Server.DeckBound.Last() == Stack && !PersonalUISplitWindow::IsOpen());
	}
	// Several items: the deck takes one item only (as retail, whose drag is one item); nothing happens.
	const int32 Bound = A.Server.DeckBound.Num();
	A.Scene->Click(A.CenterOfSlot(Player, 0));
	ItemClicked(A.ItemAt(Player, 1), true, false);
	A.Server.Sent.Reset();
	A.Drag(Item, A.CenterOfSlot(Player, 0), Deck);
	A.Server.Run();
	TestTrue(TEXT("several items onto the deck: nothing"), A.Server.DeckBound.Num() == Bound && A.Server.Sent.Num() == 0 && A.Server.Asked.Num() == 0);
	// Elsewhere drops are as before.
	A.Scene->Click(A.CenterOfSlot(Player, 0));
	A.Server.Sent.Reset();
	A.Drag(Item, A.CenterOfSlot(Player, 0), A.CenterOfSlot(Player, 50));
	A.Server.Run();
	TestTrue(TEXT("and onto a slot of the page: a move, the deck not asked"), A.Server.Sent.Num() == 1 && A.Server.DeckBound.Num() == Bound);
	PersonalUIPackWindows::HideAll();
	return true;
}

// Stage D5 1b, point 11: a side pack used opens its block (an open one stays open, the others as they were), saves it as a click
// on the column would, and scrolls the list so the block shows; a focus or the main backpack opens nothing more. Through the
// inventory page's takeover: the pack a use asked for.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackUsePackTest, "ACE.Personal.UI.Backpack.UsePack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackUsePackTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("UsePack.json"));
	FActionScene A;
	const int32 Second = Current().Packs[2].Guid, Last = Current().Packs.Last().Guid;
	SetPackOpen(Second, true);
	A.Scene->Paint();
	TestEqual(TEXT("before: the main backpack and the second pack"), A.Page->GetBlocks(), TArray<int32>({Player, Second}));
	OpenUsedPack(Last);
	for (int32 I = 0; I < 4; ++I)
	{
		A.Scene->Paint();
	}
	TestEqual(TEXT("used: its block opens, the others stay"), A.Page->GetBlocks(), TArray<int32>({Player, Second, Last}));
	{
		FOpenPacks Fresh;
		Fresh.Load(SavePath());
		Fresh.SetCharacter(FOpenPacks::Key(Current().Server, Current().Character));
		TestTrue(TEXT("saved as a click on the column would"), Fresh.IsOpen(*Current().FindPack(Last)));
	}
	{
		const float Offset = A.Page->GetScrollBox()->GetOffsetPx(), View = float(A.Page->GetScrollBox()->ViewPx());
		const int32 Top = A.Page->GetBlockTopPx(Last);
		TestTrue(FString::Printf(TEXT("scrolled into view (block at %d, view %.0f to %.0f)"), Top, Offset, Offset + View), Top >= Offset && Top < Offset + View && Offset > 0.f);
	}
	OpenUsedPack(Second);
	TestEqual(TEXT("an open block used again stays open"), A.Page->GetBlocks(), TArray<int32>({Player, Second, Last}));
	OpenUsedPack(Player);
	TestEqual(TEXT("the main backpack used: nothing more"), A.Page->GetBlocks(), TArray<int32>({Player, Second, Last}));
	// Through the inventory page's takeover (what a use's ShowPanelPage reaches).
	SetPackOpen(Last, false);
	PersonalUIMenu::RegisterKeys();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	FPersonalNewInterface::SetUsedPackForTests(Last);
	TestTrue(TEXT("the inventory page is taken over"), FPersonalNewInterface::ShowPanelPage(nullptr, TEXT("InventoryPanel_Field")));
	A.Scene->Paint();
	TestTrue(TEXT("through the takeover: the used pack's block opens"), PersonalUIBackpack::Pages().Num() > 0 && OpenPacks().IsOpen(*Current().FindPack(Last)));
	TestEqual(TEXT("the used pack is taken once"), FPersonalNewInterface::TakeUsedPack(), 0);
	return true;
}

// Stage D5 1b, point 8: the pack window's new limits: 2 to 17 across and rows, at least 16 slots showing, no more rows than the pack
// needs, the screen; a saved size outside them comes to the nearest; the head at 2, 3 and 4 across (Pin and Close in place, the
// name the room left, its menu only from 4 across). The old limits were where gvbz saw the window stop.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowLimitsTest, "ACE.Personal.UI.PackWindow.Limits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowLimitsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIPackWindows;
	FFixture Fixture(TEXT("Limits.json"));
	const FIntPoint Big(100000, 100000);
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		auto Asked = [Step, &Big](FIntPoint Steps, int32 Slots) { return InsideToSteps(Step, StepsInsidePx(Step, Steps, Slots), Big, Slots); };
		TestEqual(At + TEXT("the smallest: 2 by 8"), Asked(FIntPoint(2, 1), 102), FIntPoint(2, 8));
		TestEqual(At + TEXT("8 by 2"), Asked(FIntPoint(8, 1), 102), FIntPoint(8, 2));
		TestEqual(At + TEXT("4 by 4"), Asked(FIntPoint(4, 1), 102), FIntPoint(4, 4));
		TestEqual(At + TEXT("3 across: 6 rows (18 showing)"), Asked(FIntPoint(3, 2), 102), FIntPoint(3, 6));
		TestEqual(At + TEXT("1 across asked: 2"), Asked(FIntPoint(1, 16), 102).X, 2);
		TestEqual(At + TEXT("17 across by 2 rows"), Asked(FIntPoint(17, 2), 102), FIntPoint(17, 2));
		TestEqual(At + TEXT("2 across by 17 rows"), Asked(FIntPoint(2, 17), 102), FIntPoint(2, 17));
		TestEqual(At + TEXT("the main backpack whole at 6 across: 17 rows"), Asked(FIntPoint(6, 17), 102), FIntPoint(6, 17));
		TestEqual(At + TEXT("never more than 17 across"), Asked(FIntPoint(25, 2), 102).X, 17);
		TestEqual(At + TEXT("never more than 17 rows"), Asked(FIntPoint(4, 30), 300).Y, 17);
		TestEqual(At + TEXT("never more rows than the pack needs (24 slots at 17: 2)"), Asked(FIntPoint(17, 9), 24), FIntPoint(17, 2));
		TestEqual(At + TEXT("a saved 4 by 1: the nearest allowed, 4 by 4"), Asked(FIntPoint(4, 1), 24), FIntPoint(4, 4));
		TestEqual(At + TEXT("a saved 12 by 1 (24 slots): 12 by 2"), Asked(FIntPoint(12, 1), 24), FIntPoint(12, 2));
		// The screen: when 16 showing do not fit in its height, the window is wider.
		const FIntPoint Low = StepsInsidePx(Step, FIntPoint(17, 3), 300) + FIntPoint(4, 4);
		const FIntPoint OnLow = InsideToSteps(Step, StepsInsidePx(Step, FIntPoint(2, 8), 300), Low, 300);
		TestTrue(At + FString::Printf(TEXT("a screen 3 rows high: wider for 16 showing (%d by %d)"), OnLow.X, OnLow.Y), OnLow.Y <= 3 && OnLow.X * OnLow.Y >= 16);
		TestEqual(At + TEXT("the first time: 8 by 3 (24 slots)"), DefaultSteps(24), FIntPoint(8, 3));
	}
	TestEqual(TEXT("the spec's limits"), FString::Printf(TEXT("%s %s"), *MakeSpec(0x80000101).MinSteps.ToString(), *MakeSpec(0x80000101).MaxSteps.ToString()), FString(TEXT("X=2 Y=2 X=17 Y=17")));

	// On the desk: a saved 4 by 1 opens at 4 by 4; the head at 2, 3 and 4 across.
	FActionScene A;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const int32 Sack = Current().Packs[1].Guid;
	FPersonalUIWindowSaved Saved;
	Saved.bHasSize = true;
	Saved.Steps = FIntPoint(4, 1);
	PersonalUIBackpack::OpenPacks().SetPackWindowState(Sack, Saved);
	const TSharedPtr<SPersonalUIPackWindow> W = OpenPackWindow(A, Sack, FIntPoint(600, 200));
	if (!TestTrue(TEXT("the window"), W.IsValid()))
	{
		return true;
	}
	TestEqual(TEXT("a saved 4 by 1 opens at 4 by 4"), W->GetLayout(), FIntPoint(4, 4));
	const FString Id = PersonalUIPackWindows::IdFor(Sack);
	const int32 Button = PersonalUISizes::Px(ESize::WindowButton, 100);
	for (const int32 Across : {2, 3, 4})
	{
		D.Options.bQuickShow = true;
		if (D.BeginDrag(Id, EPersonalUIZone::Right))
		{
			D.DragTo(FIntPoint((Across - W->GetLayout().X) * 42, 0), false);
			D.EndDrag();
		}
		D.Options.bQuickShow = false;
		A.Scene->Paint();
		A.Scene->Paint();
		const FString At = FString::Printf(TEXT("%d across: "), Across);
		TestEqual(At + TEXT("the layout"), W->GetLayout().X, Across);
		TestTrue(At + TEXT("16 or more slots showing"), W->GetLayout().X * W->GetLayout().Y >= 16 || W->GetLayout().Y == RowsNeeded(24, Across));
		const FIntRect Head = RectOf(W->GetHead()), Close = RectOf(W->GetCloseButton()), Name = RectOf(W->GetNameBox());
		TestTrue(At + TEXT("Close at the head's right, 24 css px"), Close.Max.X == Head.Max.X && Close.Width() == Button && Close.Height() == Button);
		// 2026-11-30 (gvbz, audit): no Pin; the name runs to 4 css px before Close.
		TestTrue(At + FString::Printf(TEXT("the name takes the room left, up to Close (%d px)"), Name.Width()), Name.Min.X == Head.Min.X && Name.Max.X == Close.Min.X - 4 && Name.Width() > 0);
		TestEqual(At + TEXT("the name's right-click menu only from 4 across"), W->HasNameMenu(), Across >= 4);
	}
	return true;
}

// Stage D5 1b, point 9: dragging the target bar writes no file and builds nothing per mouse move; the place is saved once when the
// drag ends (D5 wrote the windows' file, and with it the pack windows' state, at every mouse move).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITargetBarDragTest, "ACE.Personal.UI.TargetBar.Drag",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITargetBarDragTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUITargetBar;
	FFixture Fixture(TEXT("TargetDrag.json"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	D.SetScreen(FIntPoint(1600, 1000), 100);
	ResetPlace();
	FPersonalUITargetSelection Sel;
	Sel.bValid = true;
	Sel.Guid = 0x70000010;
	Sel.Name = TEXT("Young Mosswart");
	SetSelectionForTests(Sel);
	FHitScene Scene(Host(), FIntPoint(1600, 1000));
	Scene.Paint();
	const FString File = PersonalUIWindows::SavePath();
	const int64 SizeBefore = IFileManager::Get().FileSize(*File);
	const FDateTime TimeBefore = IFileManager::Get().GetTimeStamp(*File);
	const int32 Saves = NumSavesForTests();
	const int32 Builds = Bar()->GetBuilds();
	const FIntPoint Start = RectPx().Min;
	// A drag: one place a frame, as the mouse moves.
	for (int32 I = 1; I <= 60; ++I)
	{
		MoveTo(Start + FIntPoint(I * 5, I * 2), false);
		Scene.Paint();
	}
	TestEqual(TEXT("during the drag the bar is drawn where the pointer took it"), RectOf(Bar()).Min, Start + FIntPoint(300, 120));
	TestEqual(TEXT("no file written during the drag"), NumSavesForTests(), Saves);
	TestTrue(TEXT("the windows' file untouched"), IFileManager::Get().FileSize(*File) == SizeBefore && IFileManager::Get().GetTimeStamp(*File) == TimeBefore);
	TestEqual(TEXT("nothing built again during the drag"), Bar()->GetBuilds(), Builds);
	EndMove();
	TestEqual(TEXT("the drag's end: saved once"), NumSavesForTests(), Saves + 1);
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *File);
		TestTrue(TEXT("its place is in the windows' file"), Text.Contains(TEXT("\"TargetBar\"")));
	}
	TestEqual(TEXT("it stays where it was let go"), RectPx().Min, Start + FIntPoint(300, 120));
	ResetPlace();
	return true;
}

// Pictures (-RenderOffscreen), stage D5 1b: the split window under an item of a pack window (its name and number centered); a
// pinned pack window with a part-filled last row (the ground behind the whole slot area, none behind the head row); pack
// windows at 2 by 8 and 17 by 2 (the head's name centered); at every step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowShapesTest, "ACE.Personal.UI.PackWindow.Shapes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowShapesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	namespace SW = PersonalUISplitWindow;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("PackShapes.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	const FString Out = PictureDir() / TEXT("PackWindowShapes");
	TArray<FString> Summary;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	FPersonalUIBackpackSnapshot S = MakeInventory(2);
	FPersonalUIBackpackPack& Pack = S.Packs[1];
	Pack.Name = TEXT("HHHH");
	Pack.Items.Reset();
	for (int32 I = 0; I < 14; ++I)
	{
		Pack.Items.Add(Item(0x80004100 + I, TEXT("Gem")));
	}
	Pack.Items[0].Tip = TEXT("HHHH");
	Pack.Items[0].Count = 250;
	const int32 PackGuid = Pack.Guid;
	const FString Id = PersonalUIPackWindows::IdFor(PackGuid);

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1200.f, Step), Css(900.f, Step));
		const int32 M = Css(48.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]]
			+ SOverlay::Slot()[SW::Host()];
		PersonalUIBackpack::SetSnapshotForTests(&S);
		auto OpenAt = [&](FIntPoint Steps, bool bPinned)
		{
			PersonalUIPackWindows::HideAll();
			D.Options = FPersonalUIDeskOptions();
			D.SetScreen(Screen, Step);
			FPersonalUIWindowSaved Saved;
			Saved.bHasSize = true;
			Saved.Steps = Steps;
			OpenPacks().SetPackWindowState(PackGuid, Saved);
			PersonalUIPackWindows::Open(PackGuid, EPersonalUIPressLook::Ready);
			D.MoveTo(Id, FIntPoint(M, M));
			PersonalUIWindows::SetPinned(Id, bPinned);
			Render(Root, Screen);
			return PersonalUIPackWindows::Find(PackGuid);
		};
		auto NameCaps = [&](const FPicture& P, const TSharedPtr<SPersonalUIPackWindow>& W, const TCHAR* What)
		{
			const FIntRect Head = RectOf(W->GetHead()), Name = RectOf(W->GetNameBox());
			const FCaps Caps = MeasureCaps(P, FIntRect(Name.Min.X, Head.Min.Y, Name.Max.X, Head.Max.Y));
			const double Middle = Head.Min.Y + Head.Height() / 2.0;
			TestTrue(At + FString::Printf(TEXT(": %s: the name centered on the head row (off %+.2f px)"), What, Caps.Middle() - Middle), Caps.bFound && FMath::Abs(Caps.Middle() - Middle) <= 0.6);
			Summary.Add(FString::Printf(TEXT("%s name | %d | off %+.2f px"), What, Step, Caps.Middle() - Middle));
		};

		// 2 by 8 and 17 by 2.
		for (const FIntPoint Steps : {FIntPoint(2, 8), FIntPoint(17, 2)})
		{
			// At 2 across the name has room for two capitals (more are cut with an ellipsis, which the measure would count).
			Pack.Name = Steps.X == 2 ? TEXT("HH") : TEXT("HHHH");
			PersonalUIBackpack::SetSnapshotForTests(&S);
			const TSharedPtr<SPersonalUIPackWindow> W = OpenAt(Steps, false);
			if (!TestTrue(At + TEXT(": the window"), W.IsValid()))
			{
				continue;
			}
			const FPicture P = Render(Root, Screen);
			const FString What = FString::Printf(TEXT("%d by %d"), Steps.X, Steps.Y);
			TestEqual(At + TEXT(": ") + What, W->GetLayout(), Steps);
			const FIntRect R = D.Rect(Id);
			SavePng(Out / FString::Printf(TEXT("%d/PackWindow_%dx%d.png"), Step, Steps.X, Steps.Y), Crop(P, FIntRect(R.Min - FIntPoint(M / 2, M / 2), R.Max + FIntPoint(M / 2, M / 2))));
			NameCaps(P, W, *What);
		}

		// 5 across: the last row has 4 slots; the ground behind the whole slot area, with the thin-line kept (the stone ground's model,
		// PersonalUIStoneGroundCheck.h). 2026-11-30 (gvbz, audit): a pack window has no Pin, so the window opened "pinned" below is as the
		// other one: its head and its scrollbar show.
		{
			PersonalUIStoneGroundCheck::FTiles Tiles;
			TestTrue(At + TEXT(": the stone tiles"), Tiles.Load(Step));
			const float GroundA = PersonalUIInterfaceLook::Alpha(PersonalUIInterfaceLook::EOpacity::PackWindow);
			auto NearModel = [&](const FPicture& Pic, FIntPoint Pt, FColor Under, FIntPoint Origin)
			{
				const FVector3d Want = PersonalUIStoneGroundCheck::Model(Tiles, Under, PersonalUIInterfaceLook::BackgroundSrgb(PersonalUIInterfaceLook::GetBackground()), Pt.X - Origin.X, Pt.Y - Origin.Y, GroundA);
				const FColor C = Pic.At(Pt.X, Pt.Y);
				return FMath::Max3(FMath::Abs(C.R - Want.X), FMath::Abs(C.G - Want.Y), FMath::Abs(C.B - Want.Z)) <= 3.0;
			};
			const TSharedPtr<SPersonalUIPackWindow> Open = OpenAt(FIntPoint(5, 5), false);
			const FPicture Unpinned = Render(Root, Screen);
			const TSharedPtr<SPersonalUIPackWindow> W = OpenAt(FIntPoint(5, 5), true);
			if (!TestTrue(At + TEXT(": the pinned window"), W.IsValid() && Open.IsValid()))
			{
				continue;
			}
			const FPicture P = Render(Root, Screen);
			// The world's color as drawn (the ground under the windows).
			const FColor GroundColor = P.At(2, 2);
			const FIntRect R = D.Rect(Id);
			SavePng(Out / FString::Printf(TEXT("%d/PackWindow_PinnedPartRow.png"), Step), Crop(P, FIntRect(R.Min - FIntPoint(M / 2, M / 2), R.Max + FIntPoint(M / 2, M / 2))));
			const FIntRect Last = RectOf(W->GetSlot(23));
			// The empty part of the last row: right of its fourth slot.
			const FIntPoint Empty(Last.Max.X + Css(20.f, Step), Last.Min.Y + Last.Height() / 2);
			const FColor Got = P.At(Empty.X, Empty.Y), Before = Unpinned.At(Empty.X, Empty.Y);
			// The ground: black at 60% over the world.
			auto Darkened = [&GroundColor](const FColor& C) { return C.R + 10 < GroundColor.R && C.G + 10 < GroundColor.G && C.B + 10 < GroundColor.B; };
			TestTrue(At + FString::Printf(TEXT(": pinned: the ground behind the empty part of the last row (%d,%d,%d; the world %d,%d,%d)"), Got.R, Got.G, Got.B, GroundColor.R, GroundColor.G, GroundColor.B),
				Darkened(Got));
			TestTrue(At + TEXT(": the same ground as unpinned there"), FMath::Abs(Got.R - Before.R) <= 2 && FMath::Abs(Got.G - Before.G) <= 2 && FMath::Abs(Got.B - Before.B) <= 2);
			// 5 by 3 scrolled to the end: the part-filled last row shows, and the scrollbar's place (pinned, the bar is hidden).
			{
				// Stage D5 1d: pinned, the scrollbar is hidden again: its place is the ground, where unpinned it is drawn.
				const TSharedPtr<SPersonalUIPackWindow> ScrolledUn = OpenAt(FIntPoint(5, 3), false);
				FPicture QU;
				if (ScrolledUn)
				{
					ScrolledUn->GetScrollBox()->SetOffsetPx(ScrolledUn->GetScrollBox()->MaxOffsetPx());
					Render(Root, Screen);
					QU = Render(Root, Screen);
				}
				const TSharedPtr<SPersonalUIPackWindow> Scrolled = OpenAt(FIntPoint(5, 3), true);
				if (TestTrue(At + TEXT(": 5 by 3 scrolls"), Scrolled.IsValid() && Scrolled->IsScrolling()))
				{
					Scrolled->GetScrollBox()->SetOffsetPx(Scrolled->GetScrollBox()->MaxOffsetPx());
					Render(Root, Screen);
					const FPicture Q = Render(Root, Screen);
					const FIntRect Box = RectOf(Scrolled->GetScrollBox());
					const FIntRect LastSlot = RectOf(Scrolled->GetSlot(23));
					const FColor AfterLast = Q.At(LastSlot.Max.X + Css(20.f, Step), LastSlot.Min.Y + LastSlot.Height() / 2);
					TestTrue(At + FString::Printf(TEXT(": scrolled pinned: the ground after the last slot (%d,%d,%d)"), AfterLast.R, AfterLast.G, AfterLast.B), Darkened(AfterLast));
					const FIntPoint BarAt(Box.Max.X - Css(5.f, Step), Box.Min.Y + Box.Height() / 2);
					const FColor Bar = Q.At(BarAt.X, BarAt.Y), BarUn = QU.W > 0 ? QU.At(BarAt.X, BarAt.Y) : FColor::Black;
					TestTrue(At + TEXT(": no Pin: the scrollbar shows"), Scrolled->GetScrollBox()->GetBar()->GetVisibility().IsVisible());
					const FIntPoint GroundOrigin = D.Rect(Id).Min + FIntPoint(2 * PersonalUISizes::Px(PersonalUISizes::ESize::Outline, Step));
					TestTrue(At + FString::Printf(TEXT(": the scrollbar is drawn at its place (%d,%d,%d)"), Bar.R, Bar.G, Bar.B), !NearModel(Q, BarAt, GroundColor, GroundOrigin));
					TestTrue(At + FString::Printf(TEXT(": and the same as in the other window (%d,%d,%d)"), BarUn.R, BarUn.G, BarUn.B), QU.W > 0 && !NearModel(QU, BarAt, GroundColor, GroundOrigin));
					SavePng(Out / FString::Printf(TEXT("%d/PackWindow_PinnedScrolled.png"), Step), Crop(Q, FIntRect(D.Rect(Id).Min - FIntPoint(M / 2, M / 2), D.Rect(Id).Max + FIntPoint(M / 2, M / 2))));
				}
				OpenAt(FIntPoint(5, 5), true);
			}
			// 2026-11-30: the head row always shows (no Pin); the thin-line and the dark edge outside it.
			const int32 One = PersonalUISizes::Px(PersonalUISizes::ESize::Outline, Step);
			TestTrue(At + TEXT(": the head's name and Close show"), W->GetCloseButton()->GetVisibility().IsVisible() && W->GetNameBox()->GetVisibility().IsVisible());
			const FColor Line = P.At(R.Min.X + One, R.Min.Y + R.Height() / 2);
			const FColor Want = PersonalUIPaint::ThinLine().ToFColor(true);
			TestTrue(At + FString::Printf(TEXT(": the thin-line kept (%d,%d,%d)"), Line.R, Line.G, Line.B), FMath::Abs(Line.R - Want.R) <= 3 && FMath::Abs(Line.G - Want.G) <= 3 && FMath::Abs(Line.B - Want.B) <= 3);
			const FColor Outer = P.At(R.Min.X, R.Min.Y + R.Height() / 2);
			TestTrue(At + FString::Printf(TEXT(": the dark edge outside it (%d,%d,%d)"), Outer.R, Outer.G, Outer.B), Outer.R + 20 < GroundColor.R && Outer.G + 20 < GroundColor.G);
		}

		// The split window under an item of the pack window, its name's and number's capitals centered.
		{
			const TSharedPtr<SPersonalUIPackWindow> W = OpenAt(FIntPoint(8, 3), false);
			if (!TestTrue(At + TEXT(": the pack window for the split window"), W.IsValid()))
			{
				continue;
			}
			SW::NoteMenuHost(W->GetHost().Get());
			FPersonalUITargetSelection Sel;
			Sel.bValid = true;
			Sel.Guid = Pack.Items[0].Guid;
			PersonalUITargetBar::SetSelectionForTests(Sel);
			TestTrue(At + TEXT(": the split window opens"), SW::Open(Pack.Items[0].Guid));
			// The reference's number.
			SW::SetQuantity(107);
			Render(Root, Screen);
			const FPicture P = Render(Root, Screen);
			const FIntRect Slot = RectOf(W->GetSlot(0));
			const TSharedPtr<SPersonalUITargetBar> Box = SW::Widget();
			const FIntRect Rect = RectOf(Box);
			TestTrue(At + FString::Printf(TEXT(": drawn 4 css px under the slot, on its left edge (%d,%d; slot %d,%d)"), Rect.Min.X, Rect.Min.Y, Slot.Min.X, Slot.Max.Y),
				Rect.Min.X == Slot.Min.X && Rect.Min.Y == Slot.Max.Y + Css(4.f, Step) && Rect.Size() == SW::SizePx(Step));
			SavePng(Out / FString::Printf(TEXT("%d/SplitWindow_UnderItem.png"), Step), Crop(P, FIntRect(D.Rect(Id).Min - FIntPoint(M / 2, M / 2), FIntPoint(FMath::Max(D.Rect(Id).Max.X, Rect.Max.X), FMath::Max(D.Rect(Id).Max.Y, Rect.Max.Y)) + FIntPoint(M / 2, M / 2))));
			const FIntRect Name = RectOf(Box->GetNameBox());
			const FCaps BoxNameCaps = MeasureCaps(P, Name);
			const double NameMiddle = Name.Min.Y + Name.Height() / 2.0;
			TestTrue(At + FString::Printf(TEXT(": the split window's name centered (off %+.2f px)"), BoxNameCaps.Middle() - NameMiddle), BoxNameCaps.bFound && FMath::Abs(BoxNameCaps.Middle() - NameMiddle) <= 0.6);
			Summary.Add(FString::Printf(TEXT("Split window name | %d | off %+.2f px"), Step, BoxNameCaps.Middle() - NameMiddle));
			const FIntRect Number = RectOf(Box->GetNumberBox());
			const double Middle = Number.Min.Y + Number.Height() / 2.0;
			const FCaps Caps = MeasureCaps(P, FIntRect(Number.Min.X + Css(3.f, Step), Number.Min.Y + Css(2.f, Step), Number.Max.X - Css(3.f, Step), Number.Max.Y - Css(2.f, Step)));
			TestTrue(At + FString::Printf(TEXT(": the split window's number centered (off %+.2f px)"), Caps.Middle() - Middle), Caps.bFound && FMath::Abs(Caps.Middle() - Middle) <= 0.6);
			Summary.Add(FString::Printf(TEXT("Split window number | %d | off %+.2f px"), Step, Caps.Middle() - Middle));
			SW::Close(TEXT("test"));
		}
		PersonalUIPackWindows::HideAll();
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	for (const FString& Line : Summary)
	{
		AddInfo(Line);
	}
	return true;
}

// 2026-11-30 (gvbz, audit): a pack window has no Pin, so its pinned ground and hidden scrollbar are no longer used; the test of them
// (ACE.Personal.UI.PackWindow.PinnedGround) is gone with them. ACE.Personal.UI.Audit.PackWindowNoPin checks that it cannot be pinned.

// 2026-11-30 (gvbz, audit): ACE.Personal.UI.PackWindow.PinnedFlush (two pinned pack windows flush against the screen and each other) is
// gone for the same reason: a pack window is never pinned.

// Stage D5 1c, points 2 and 3: the hourglass. Slate asks for the cursor only on a pointer move, so each change asks for it again
// (two frames) with the pointer still; every cursor kind a surface gives (the new windows' body, move and resize zones, a retail
// window, a plugin window, the world) maps to the hourglass; every series; one slow item shows it after 0.3 s, a fast one never.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackBusyCursorTest, "ACE.Personal.UI.Backpack.BusyCursor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackBusyCursorTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("BusyCursor.json"));
	FActionScene A;
	int32 Queries = 0;
	A.EnvCopy.RequestCursorQuery = [&Queries] { ++Queries; };
	PersonalUIBackpack::SetEnvForTests(&A.EnvCopy);
	const int32 PackGuid = Current().Packs[1].Guid;

	// The mapping: a bare viewport with the game's software cursors (the default one and the windows' move and resize ones).
	UGameViewportClient* Viewport = NewObject<UGameViewportClient>(GEngine);
	PersonalUIBusyCursor::ResetForTests();
	ON_SCOPE_EXIT { PersonalUIBusyCursor::ResetForTests(); };
	TMap<EMouseCursor::Type, TSharedPtr<SWidget>> Own;
	for (const EMouseCursor::Type Kind : {EMouseCursor::Default, EMouseCursor::CardinalCross, EMouseCursor::ResizeUpDown, EMouseCursor::ResizeLeftRight,
		EMouseCursor::ResizeSouthEast, EMouseCursor::ResizeSouthWest})
	{
		const TSharedRef<SWidget> W = SNew(SBox);
		Own.Add(Kind, W);
		Viewport->SetSoftwareCursorWidget(Kind, TSharedPtr<SWidget>(W));
	}
	const TSharedRef<SWidget> Busy = SNew(SBox);
	// What each surface answers when Slate asks it for the cursor (its body, and its edges or a move with the UI unlocked).
	struct FSurface { const TCHAR* Name; EMouseCursor::Type Kind; };
	const FSurface Surfaces[] = {
		{TEXT("a new window's body"), SPersonalUIFrameWindow::CursorFor(EPersonalUIZone::Body)},
		{TEXT("a new window, UI unlocked (move)"), SPersonalUIFrameWindow::CursorFor(EPersonalUIZone::Move)},
		{TEXT("a new window's left edge"), SPersonalUIFrameWindow::CursorFor(EPersonalUIZone::Left)},
		{TEXT("a new window's bottom edge"), SPersonalUIFrameWindow::CursorFor(EPersonalUIZone::Bottom)},
		{TEXT("a new window's corner"), SPersonalUIFrameWindow::CursorFor(EPersonalUIZone::BottomRight)},
		{TEXT("a new window's other corner"), SPersonalUIFrameWindow::CursorFor(EPersonalUIZone::TopRight)},
		{TEXT("a retail window (the chest's, the vendor's)"), EMouseCursor::Default},
		{TEXT("a retail window's edge"), EMouseCursor::ResizeLeftRight},
		{TEXT("a plugin window"), EMouseCursor::Default},
		{TEXT("the world"), EMouseCursor::Default}};
	auto Mapped = [Viewport](EMouseCursor::Type Kind)
	{
		const TOptional<TSharedRef<SWidget>> W = Viewport->MapCursor(nullptr, FCursorReply::Cursor(Kind));
		return W.IsSet() ? TSharedPtr<SWidget>(W.GetValue()) : TSharedPtr<SWidget>();
	};
	TestTrue(TEXT("on"), PersonalUIBusyCursor::Apply(Viewport, Busy, true));
	for (const FSurface& Surface : Surfaces)
	{
		TestTrue(FString(TEXT("busy: the hourglass over ")) + Surface.Name, Mapped(Surface.Kind) == TSharedPtr<SWidget>(Busy));
	}
	TestTrue(TEXT("off"), PersonalUIBusyCursor::Apply(Viewport, nullptr, false));
	for (const FSurface& Surface : Surfaces)
	{
		TestTrue(FString(TEXT("after: its own cursor over ")) + Surface.Name, Mapped(Surface.Kind) == Own.FindRef(Surface.Kind));
	}
	TestFalse(TEXT("off twice: nothing"), PersonalUIBusyCursor::Apply(Viewport, nullptr, false));

	// Every series, the pointer still (no move at all): asked for again on two frames when the hourglass comes and when it goes.
	A.Server.PollsToAnswer = 4;
	struct FSeriesCase { ESeries Series; EStepKind Kind; int32 Target; const TCHAR* Name; };
	const FSeriesCase Cases[] = {
		{ESeries::Move, EStepKind::Move, PackGuid, TEXT("moving")},
		{ESeries::Give, EStepKind::Give, Npc, TEXT("giving")},
		{ESeries::Sell, EStepKind::SellAdd, 0, TEXT("adding to a sell list")},
		{ESeries::Drop, EStepKind::Drop, 0, TEXT("dropping")}};
	int32 Next = 0;
	for (const FSeriesCase& Case : Cases)
	{
		FDropPlan Plan;
		Plan.Series = Case.Series;
		for (int32 I = 0; I < 3; ++I)
		{
			Plan.Steps.Add(MakeStep(Case.Kind, A.ItemAt(Player, Next++), Case.Target, I));
		}
		A.Server.BusyCursorChanges = 0;
		const int32 Before = Queries;
		TestTrue(FString(Case.Name) + TEXT(": the series starts"), RunPlan(Plan));
		PersonalUIBackpack::TickActions();
		TestTrue(FString(Case.Name) + TEXT(": the hourglass on"), A.Server.bBusyCursor && IsBusyCursorShown());
		PersonalUIBackpack::TickActions();
		TestEqual(FString(Case.Name) + TEXT(": the cursor asked for again on two frames, the pointer still"), Queries - Before, 2);
		A.Server.Clock += 0.1;
		PersonalUIBackpack::TickActions();
		TestEqual(FString(Case.Name) + TEXT(": nothing more asked while it stays"), Queries - Before, 2);
		A.Server.Run();
		A.Server.Clock += 1.0;
		PersonalUIBackpack::TickActions();
		PersonalUIBackpack::TickActions();
		TestFalse(FString(Case.Name) + TEXT(": the hourglass off after"), A.Server.bBusyCursor);
		TestEqual(FString(Case.Name) + TEXT(": on once, off once"), A.Server.BusyCursorChanges, 2);
		TestEqual(FString(Case.Name) + TEXT(": asked for again on two frames when it went"), Queries - Before, 4);
	}

	// Point 3: one item that waits for the server (into a chest: about 1 s): the hourglass after 0.3 s until the answer, no tooltip.
	{
		const int32 Chest = 0x70001000;
		const int32 One = A.ItemAt(Player, Next++);
		A.Server.Outside.Add(One);
		A.Server.PollsToAnswer = 10;
		A.Server.BusyCursorChanges = 0;
		const int32 Before = Queries;
		FDropPlan Plan;
		FStep Step = MakeStep(EStepKind::Move, One, Chest, 0);
		Step.bOutside = true;
		Plan.Steps.Add(Step);
		TestTrue(TEXT("one slow item: starts"), RunPlan(Plan));
		for (int32 I = 0; I < 2; ++I)
		{
			A.Server.Clock += 0.1;
			PersonalUIBackpack::TickActions();
		}
		TestFalse(TEXT("one slow item: no hourglass at 0.2 s"), A.Server.bBusyCursor || IsBusyCursorShown());
		A.Server.Clock += 0.15;
		PersonalUIBackpack::TickActions();
		TestTrue(TEXT("one slow item: the hourglass at 0.35 s"), A.Server.bBusyCursor && IsBusyCursorShown());
		TestTrue(TEXT("one slow item: no progress tooltip"), ProgressText().IsEmpty());
		PersonalUIBackpack::TickActions();
		TestEqual(TEXT("one slow item: the cursor asked for again, the pointer still"), Queries - Before, 2);
		TestTrue(TEXT("one slow item: still waiting"), IsBusy());
		A.Server.Run();
		PersonalUIBackpack::TickActions();
		PersonalUIBackpack::TickActions();
		TestFalse(TEXT("one slow item: answered, the hourglass off at once"), A.Server.bBusyCursor || IsBusyCursorShown());
		TestEqual(TEXT("one slow item: on once, off once"), A.Server.BusyCursorChanges, 2);
		TestEqual(TEXT("one slow item: asked again when it went"), Queries - Before, 4);
		TestFalse(TEXT("one slow item: it went into the chest"), A.ItemAt(Player, Next - 1) == One);
	}
	// One fast item (answered at the first poll, 0.1 s): nothing.
	{
		A.Server.PollsToAnswer = 1;
		A.Server.BusyCursorChanges = 0;
		const int32 Before = Queries;
		FDropPlan Plan;
		Plan.Steps.Add(MakeStep(EStepKind::Move, A.ItemAt(Player, Next++), PackGuid, 0));
		TestTrue(TEXT("one fast item: starts"), RunPlan(Plan));
		A.Server.Run();
		PersonalUIBackpack::TickActions();
		TestFalse(TEXT("one fast item: done"), IsBusy());
		TestEqual(TEXT("one fast item: no hourglass"), A.Server.BusyCursorChanges, 0);
		TestEqual(TEXT("one fast item: nothing asked"), Queries - Before, 0);
	}
	return true;
}

// Stage D5 1c, point 4: a submenu of the right-click menu piece opens to the right of its row; with no room there, to the left; it
// is kept inside the screen's top and bottom. At the right edge and in the bottom right corner, a submenu's submenu too, at every step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuSubmenuOnScreenTest, "ACE.Personal.UI.Menu.SubmenuOnScreen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuSubmenuOnScreenTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("SubmenuOnScreen.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	ON_SCOPE_EXIT { SPersonalUIMenu::SetScreenForTests(TOptional<FSlateRect>()); };
	// As Move to Pack: eight packs, the last with a submenu of its own.
	auto MakeItems = []
	{
		TArray<FPersonalUIMenuItem> Items;
		for (const TCHAR* Text : {TEXT("Use"), TEXT("Examine"), TEXT("Split Stack"), TEXT("Move to Pack")})
		{
			Items.AddDefaulted_GetRef().Text = Text;
		}
		for (int32 P = 0; P < 8; ++P)
		{
			FPersonalUIMenuItem& Pack = Items[3].Sub.AddDefaulted_GetRef();
			Pack.Text = FString::Printf(TEXT("Pack with a long name %d"), P + 1);
		}
		Items[3].Sub[7].Sub.AddDefaulted_GetRef().Text = TEXT("Deeper");
		Items[3].Sub[7].Sub.AddDefaulted_GetRef().Text = TEXT("Deeper still");
		return Items;
	};
	auto AbsRect = [](const FArrangedWidget& W)
	{
		const FVector2f P = W.Geometry.GetAbsolutePosition(), S = W.Geometry.GetAbsoluteSize();
		return FIntRect(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y), FMath::RoundToInt(P.X + S.X), FMath::RoundToInt(P.Y + S.Y));
	};
	// The submenu's place as arranged for a menu at a point (desktop pixels).
	auto SubRect = [&AbsRect](const TSharedRef<SPersonalUIMenu>& Menu, FIntPoint At, FIntRect& OutSub) -> bool
	{
		const FIntPoint Size = Menu->SizePx();
		const FGeometry G = FGeometry::MakeRoot(FVector2D(Size), FSlateLayoutTransform(FVector2D(At)));
		FArrangedChildren Arranged(EVisibility::All);
		Menu->ArrangeChildren(G, Arranged);
		for (int32 I = 0; I < Arranged.Num(); ++I)
		{
			if (Arranged[I].Widget == Menu->GetSub())
			{
				OutSub = AbsRect(Arranged[I]);
				return true;
			}
		}
		return false;
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString AtStep = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntRect Screen(0, 0, Css(1200.f, Step), Css(800.f, Step));
		SPersonalUIMenu::SetScreenForTests(FSlateRect(float(Screen.Min.X), float(Screen.Min.Y), float(Screen.Max.X), float(Screen.Max.Y)));
		const TSharedRef<SPersonalUIMenu> Menu = SNew(SPersonalUIMenu).Items(MakeItems());
		Menu->OpenSub(3);
		if (!TestTrue(AtStep + TEXT(": the submenu opens"), Menu->GetSub().IsValid()))
		{
			continue;
		}
		const FIntPoint Size = Menu->SizePx();
		const FIntPoint SubSize = Menu->GetSub()->SizePx();
		// The submenu's first row level with the row that opened it: its top is the row's top less the frame and padding.
		const int32 Level = Menu->RowTopPx(3) - Menu->RowTopPx(0);
		// Room to the right: there, level with its row.
		{
			const FIntPoint At(Css(100.f, Step), Css(100.f, Step));
			FIntRect Sub;
			if (TestTrue(AtStep + TEXT(": room: the submenu arranged"), SubRect(Menu, At, Sub)))
			{
				TestEqual(AtStep + TEXT(": room: to the right of the menu"), Sub.Min.X, At.X + Size.X);
				TestEqual(AtStep + TEXT(": room: level with its row"), Sub.Min.Y, At.Y + Level);
				TestEqual(AtStep + TEXT(": room: its size"), Sub.Size(), SubSize);
			}
		}
		// At the right screen edge (the menu touching it): to the left of the menu, inside the screen.
		{
			const FIntPoint At(Screen.Max.X - Size.X, Css(100.f, Step));
			FIntRect Sub;
			if (TestTrue(AtStep + TEXT(": right edge: arranged"), SubRect(Menu, At, Sub)))
			{
				TestEqual(AtStep + FString::Printf(TEXT(": right edge: to the left of the menu (%d,%d-%d,%d; menu at %d)"), Sub.Min.X, Sub.Min.Y, Sub.Max.X, Sub.Max.Y, At.X), Sub.Max.X, At.X);
				TestTrue(AtStep + TEXT(": right edge: inside the screen"), Sub.Min.X >= Screen.Min.X && Sub.Max.X <= Screen.Max.X && Sub.Min.Y >= Screen.Min.Y && Sub.Max.Y <= Screen.Max.Y);
				TestEqual(AtStep + TEXT(": right edge: still level with its row"), Sub.Min.Y, At.Y + Level);
				AddInfo(FString::Printf(TEXT("%d | right edge | menu %d,%d %dx%d | submenu %d,%d-%d,%d"), Step, At.X, At.Y, Size.X, Size.Y, Sub.Min.X, Sub.Min.Y, Sub.Max.X, Sub.Max.Y));
			}
		}
		// A little room to the right, not enough: to the left too.
		{
			const FIntPoint At(Screen.Max.X - Size.X - SubSize.X / 2, Css(100.f, Step));
			FIntRect Sub;
			if (TestTrue(AtStep + TEXT(": half the room: arranged"), SubRect(Menu, At, Sub)))
			{
				TestEqual(AtStep + TEXT(": half the room: to the left"), Sub.Max.X, At.X);
			}
		}
		// In the bottom right corner: to the left, and up until its bottom is the screen's.
		{
			const FIntPoint At(Screen.Max.X - Size.X, Screen.Max.Y - Size.Y);
			FIntRect Sub;
			if (TestTrue(AtStep + TEXT(": corner: arranged"), SubRect(Menu, At, Sub)))
			{
				TestEqual(AtStep + TEXT(": corner: to the left of the menu"), Sub.Max.X, At.X);
				TestEqual(AtStep + FString::Printf(TEXT(": corner: its bottom on the screen's (%d)"), Sub.Max.Y), Sub.Max.Y, Screen.Max.Y);
				TestTrue(AtStep + TEXT(": corner: inside the screen"), Sub.Min.X >= Screen.Min.X && Sub.Min.Y >= Screen.Min.Y);
				AddInfo(FString::Printf(TEXT("%d | corner | menu %d,%d %dx%d | submenu %d,%d-%d,%d"), Step, At.X, At.Y, Size.X, Size.Y, Sub.Min.X, Sub.Min.Y, Sub.Max.X, Sub.Max.Y));
				// The submenu's own submenu, from where the submenu now is.
				const TSharedPtr<SPersonalUIMenu> Inner = Menu->GetSub();
				Inner->OpenSub(7);
				FIntRect Deeper;
				if (TestTrue(AtStep + TEXT(": corner: the submenu's submenu arranged"), SubRect(Inner.ToSharedRef(), Sub.Min, Deeper)))
				{
					TestEqual(AtStep + TEXT(": corner: the submenu's submenu to its left"), Deeper.Max.X, Sub.Min.X);
					TestTrue(AtStep + FString::Printf(TEXT(": corner: the submenu's submenu inside the screen (%d,%d-%d,%d)"), Deeper.Min.X, Deeper.Min.Y, Deeper.Max.X, Deeper.Max.Y),
						Deeper.Min.X >= Screen.Min.X && Deeper.Max.X <= Screen.Max.X && Deeper.Min.Y >= Screen.Min.Y && Deeper.Max.Y <= Screen.Max.Y);
				}
				Inner->CloseSub();
			}
		}
		// The bottom edge alone (room to the right): to the right, moved up inside the screen.
		{
			const FIntPoint At(Css(100.f, Step), Screen.Max.Y - Size.Y);
			FIntRect Sub;
			if (TestTrue(AtStep + TEXT(": bottom edge: arranged"), SubRect(Menu, At, Sub)))
			{
				TestEqual(AtStep + TEXT(": bottom edge: to the right"), Sub.Min.X, At.X + Size.X);
				TestEqual(AtStep + TEXT(": bottom edge: its bottom on the screen's"), Sub.Max.Y, Screen.Max.Y);
			}
		}
	}
	// The rule itself: no room on either side keeps the submenu inside the screen.
	const FIntPoint Tight = SPersonalUIMenu::SubPlacePx(FIntPoint(50, 0), FIntPoint(200, 100), FIntPoint(300, 50), 10, FSlateRect(0.f, 0.f, 400.f, 300.f));
	TestEqual(TEXT("no room either side: shifted inside the screen"), FIntPoint(50 + Tight.X, Tight.Y), FIntPoint(100, 10));
	return true;
}
// Stage D5 1d, point 3, changed by gvbz on 2026-11-27: the submenu arrow points left when its list opens to the left: menu_arrow
// drawn mirrored in its own place at the row's right end; the text and the rest of the row are unchanged. The way a row's list
// opens is known before it is open. At every step; pictures with a renderer.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMenuSubmenuArrowTest, "ACE.Personal.UI.Menu.SubmenuArrow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMenuSubmenuArrowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	const bool bPictures = !GUsingNullRHI && FApp::CanEverRender();
	FFixture Fixture(TEXT("SubmenuArrow.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	ON_SCOPE_EXIT { SPersonalUIMenu::SetScreenForTests(TOptional<FSlateRect>()); };
	const FString Out = PictureDir() / TEXT("MenuSubmenuArrow");
	TArray<FString> Summary;
	auto MakeItems = []
	{
		TArray<FPersonalUIMenuItem> Items;
		for (const TCHAR* Text : {TEXT("Use"), TEXT("Examine"), TEXT("Split Stack"), TEXT("Move to Pack")})
		{
			Items.AddDefaulted_GetRef().Text = Text;
		}
		for (int32 P = 0; P < 6; ++P)
		{
			Items[3].Sub.AddDefaulted_GetRef().Text = FString::Printf(TEXT("Pack %d"), P + 1);
		}
		return Items;
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const TSharedRef<SPersonalUIMenu> Menu = SNew(SPersonalUIMenu).Items(MakeItems());
		const FIntPoint Size = Menu->SizePx();
		const FIntPoint SubSize = SPersonalUIMenu::MeasurePx(MakeItems()[3].Sub, false, 150, Step);
		const int32 M = Css(24.f, Step);
		// The menu with room for its list on the left; the screen ends at the menu's right (to the left) or far after it (to the right).
		const FIntPoint MenuAt(SubSize.X + M, M);
		const FIntPoint Canvas(MenuAt.X + Size.X + M, MenuAt.Y + Size.Y + M);
		const FSlateRect Narrow(0.f, 0.f, float(MenuAt.X + Size.X), float(Canvas.Y + 4000));
		const FSlateRect Wide(0.f, 0.f, float(Canvas.X + 4000), float(Canvas.Y + 4000));
		// Logic: as arranged at that place, before the list is open, and with it open.
		auto Arrange = [&]
		{
			const FGeometry G = FGeometry::MakeRoot(FVector2D(Size), FSlateLayoutTransform(FVector2D(MenuAt)));
			FArrangedChildren Arranged(EVisibility::All);
			Menu->ArrangeChildren(G, Arranged);
		};
		for (const bool bLeft : {false, true})
		{
			SPersonalUIMenu::SetScreenForTests(bLeft ? Narrow : Wide);
			Menu->CloseSub();
			Arrange();
			const FString Way = bLeft ? TEXT(": no room on the right") : TEXT(": room on the right");
			TestEqual(At + Way + TEXT(": Move to Pack's list opens that way, before it is open"), Menu->GetRows()[3]->OpensLeft(), bLeft);
			TestFalse(At + Way + TEXT(": a row without a list has no way"), Menu->GetRows()[0]->OpensLeft());
			Menu->OpenSub(3);
			Arrange();
			TestEqual(At + Way + TEXT(": open, the list is on that side"), Menu->GetSubPlacePx().X < 0, bLeft);
			TestEqual(At + Way + TEXT(": open, the row still says so"), Menu->GetRows()[3]->OpensLeft(), bLeft);
			Menu->CloseSub();
		}
		if (!bPictures)
		{
			continue;
		}
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			// Outside the scaler a unit is a pixel (the renderer at DPI 1).
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(float(MenuAt.X), float(MenuAt.Y), 0.f, 0.f)[SNew(SPersonalUIScaler)[Menu]];
		auto Picture = [&](const FSlateRect& Screen)
		{
			SPersonalUIMenu::SetScreenForTests(Screen);
			Render(Root, Canvas);
			Render(Root, Canvas);
			return Render(Root, Canvas);
		};
		const FPicture Right = Picture(Wide), Left = Picture(Narrow);
		const FIntRect Row = RectOf(Menu->GetRows()[3]);
		const FIntRect Menu0 = FIntRect(MenuAt, MenuAt + Size);
		SavePng(Out / FString::Printf(TEXT("%d/Menu_MoveToPack_Right.png"), Step), Crop(Right, FIntRect(Menu0.Min - FIntPoint(M, M), Menu0.Max + FIntPoint(M, M))));
		SavePng(Out / FString::Printf(TEXT("%d/Menu_MoveToPack_Left.png"), Step), Crop(Left, FIntRect(Menu0.Min - FIntPoint(M, M), Menu0.Max + FIntPoint(M, M))));
		TestTrue(At + FString::Printf(TEXT(": the row where it was arranged (%d,%d-%d,%d)"), Row.Min.X, Row.Min.Y, Row.Max.X, Row.Max.Y), Row.Width() > Css(100.f, Step) && Row.Min.X >= Menu0.Min.X && Row.Max.X <= Menu0.Max.X);
		// The arrow's pixels: bright (gold) against the dark stone row, in the 28 css px margin it is drawn in. Its columns from the
		// texture: W - A to W - B of the row.
		const int32 Margin = Css(28.f, Step);
		const FIntPoint FromRight = SPersonalUIMenuRow::ArrowColumnsFromRightPx(Step);
		const int32 ArrowFrom = Row.Max.X - FromRight.X, ArrowTo = Row.Max.X - FromRight.Y;
		auto Bright = [](const FPicture& P, int32 X, int32 Y) { return P.Luma(X, Y) > 90.f; };
		int32 Arrow = 0, Mismatch = 0, Outside = 0, Flipped = 0, MinX = MAX_int32, MaxX = MIN_int32, LMinX = MAX_int32, LMaxX = MIN_int32;
		for (int32 Y = Row.Min.Y; Y < Row.Max.Y; ++Y)
		{
			for (int32 X = Row.Max.X - Margin; X < Row.Max.X; ++X)
			{
				const bool bR = Bright(Right, X, Y), bL = Bright(Left, X, Y);
				const bool bIn = X >= ArrowFrom && X <= ArrowTo;
				Arrow += bR ? 1 : 0;
				if (bR) { MinX = FMath::Min(MinX, X - Row.Min.X); MaxX = FMath::Max(MaxX, X - Row.Min.X); }
				if (bL) { LMinX = FMath::Min(LMinX, X - Row.Min.X); LMaxX = FMath::Max(LMaxX, X - Row.Min.X); }
				// Both arrows inside the arrow's columns; to the left, each pixel is the right one mirrored on the arrow's middle.
				Outside += !bIn && (bR || bL) ? 1 : 0;
				Mismatch += bIn && Bright(Left, ArrowFrom + ArrowTo - X, Y) != bR ? 1 : 0;
				Flipped += bIn && bL != bR ? 1 : 0;
			}
		}
		TestTrue(At + FString::Printf(TEXT(": to the right, the arrow in the right margin (%d px, columns %d-%d of %d)"), Arrow, MinX, MaxX, Row.Width()), Arrow > 6);
		TestEqual(At + FString::Printf(TEXT(": both arrows in the arrow's columns %d-%d, bright pixels outside"), ArrowFrom - Row.Min.X, ArrowTo - Row.Min.X), Outside, 0);
		TestEqual(At + FString::Printf(TEXT(": to the left, the arrow mirrored in its place (columns %d-%d), pixels that differ"), LMinX, LMaxX), Mismatch, 0);
		TestTrue(At + FString::Printf(TEXT(": to the left, the arrow points the other way (%d pixels differ from the right one)"), Flipped), Flipped > 0);
		// The rest of the row, its text included, is the same either way: the text stays lined up with the other rows.
		int32 RowRest = 0;
		for (int32 Y = Row.Min.Y; Y < Row.Max.Y; ++Y)
		{
			for (int32 X = Row.Min.X; X < Row.Max.X; ++X)
			{
				if (X >= ArrowFrom && X <= ArrowTo)
				{
					continue;
				}
				const FColor A = Right.At(X, Y), B = Left.At(X, Y);
				RowRest += FMath::Abs(A.R - B.R) > 2 || FMath::Abs(A.G - B.G) > 2 || FMath::Abs(A.B - B.B) > 2 ? 1 : 0;
			}
		}
		TestEqual(At + TEXT(": the row outside the arrow's columns unchanged (text not moved), pixels that differ"), RowRest, 0);
		auto FirstText = [&](const FPicture& P)
		{
			for (int32 X = Row.Min.X; X < Row.Max.X - Margin; ++X)
			{
				for (int32 Y = Row.Min.Y + Css(6.f, Step); Y < Row.Max.Y - Css(6.f, Step); ++Y)
				{
					if (Bright(P, X, Y))
					{
						return X - Row.Min.X;
					}
				}
			}
			return -1;
		};
		const int32 TextR = FirstText(Right), TextL = FirstText(Left);
		TestTrue(At + FString::Printf(TEXT(": the text starts at the same column (%d to the right, %d to the left)"), TextR, TextL), TextR >= 0 && TextR == TextL);
		TestTrue(At + FString::Printf(TEXT(": to the left, the text before the arrow (text from %d, arrow from %d)"), TextL, LMinX), TextL >= 0 && TextL < LMinX);
		Summary.Add(FString::Printf(TEXT("%d | row %d px | arrow columns %d-%d | to the right: %d-%d | to the left: %d-%d | text from %d, to the left %d | mismatches %d | flipped %d | rest of the row %d"),
			Step, Row.Width(), ArrowFrom - Row.Min.X, ArrowTo - Row.Min.X, MinX, MaxX, LMinX, LMaxX, TextR, TextL, Mismatch, Flipped, RowRest));
		SavePng(Out / FString::Printf(TEXT("%d/Menu_Arrow_Pair.png"), Step), Pair(Crop(Right, Row), Crop(Left, Row)));
	}
	SPersonalUIMenu::SetScreenForTests(TOptional<FSlateRect>());
	if (bPictures)
	{
		FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	}
	for (const FString& Line : Summary)
	{
		AddInfo(Line);
	}
	return true;
}
// ---------------------------------------------------------------------------------------------------------------------------
// 2026-11-28: the target bar in the retail toolbar's layout, the retail toolbar and spell bar replaced, the Action Deck held on,
// and the main pack's own symbol in the pack column.

namespace PersonalUIBackpackTests
{
	/** The bar's world in a test: the combat mode, the ammo, the open sections and the Backpack, and what the bar did. */
	struct FToolbarWorld
	{
		int32 Mode = int32(ACECombatMode::NonCombat);
		int32 Ammo = 0;
		bool bPackOpen = false;
		bool bDragOver = false;
		TSet<int32> Open;
		TSet<int32> Enabled = {0, 1, 2, 3};
		TArray<FString> Did;
		PersonalUITargetToolbar::FEnv Env;

		FToolbarWorld()
		{
			Env.CombatMode = [this] { return Mode; };
			Env.Ammo = [this] { return Ammo; };
			Env.IsPackOpen = [this] { return bPackOpen; };
			Env.IsSectionOpen = [this](int32 Gem) { return Open.Contains(Gem); };
			Env.IsGemEnabled = [this](int32 Gem) { return Enabled.Contains(Gem); };
			Env.ClickStance = [this] { Did.Add(TEXT("stance")); };
			Env.ClickPack = [this] { Did.Add(TEXT("pack")); bPackOpen = !bPackOpen; };
			Env.ClickGem = [this](int32 Gem)
			{
				Did.Add(FString::Printf(TEXT("gem %d"), Gem));
				if (Open.Contains(Gem))
				{
					Open.Remove(Gem);
				}
				else
				{
					Open.Add(Gem);
				}
			};
			Env.Use = [this] { Did.Add(PersonalUITargetBar::Selection().bValid ? TEXT("use selected") : TEXT("use cursor")); };
			Env.Examine = [this] { Did.Add(PersonalUITargetBar::Selection().bValid ? TEXT("examine selected") : TEXT("examine cursor")); };
			Env.PutInMainPack = [this](int32 Item, int32 Amount) { Did.Add(FString::Printf(TEXT("main pack 0x%08X x%d"), uint32(Item), Amount)); };
			Env.IsDragOverPack = [this] { return bDragOver; };
			PersonalUITargetToolbar::SetEnvForTests(&Env);
		}
		~FToolbarWorld()
		{
			PersonalUITargetToolbar::SetEnvForTests(nullptr);
		}
		FString Last() const { return Did.Num() ? Did.Last() : FString(); }
	};

	FPersonalUITargetSelection ManaTargetOf(int32 Guid, const TCHAR* Name, float Mana)
	{
		FPersonalUITargetSelection S = TargetOf(Guid, Name);
		S.bShowMana = true;
		S.Mana = Mana;
		return S;
	}
}

// Logic: the places at every step (whole pixels from the README's numbers), the ground for each combat mode, held and the pack,
// the stance's click, each gem's open, close and on state, World and Settings doing nothing, the hand and the glass with and without
// a selection, the name alone, with health, with mana, nothing selected; the pack following the Backpack; a drop on the pack (one
// item as retail's, several by the Backpack's rules); the gems through the real main menu and takeovers; the retail toolbar and spell
// bar replaced with the new interface; the Action Deck held on with its saved setting untouched.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIToolbarLogicTest, "ACE.Personal.UI.Toolbar.Logic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIToolbarLogicTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUITargetToolbar;
	FFixture Fixture(TEXT("Toolbar.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());

	// The places, from the README (css px at 100%) on whole pixels at every step.
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		const FLayoutPx L = Layout(Step);
		const FIntPoint Ground = FPersonalUIStyle::Get().ManifestSizeAt(TEXT("toolbar_ground_peace_closed"), Step);
		TestEqual(At + TEXT("the ground is the baked picture's size"), L.Ground.Size(), Ground);
		// 2026-11-29: the box 350 by 69, the pack window's thin line and dark edge outside it (1 css px each: the size table's outline).
		const int32 One = PersonalUISizes::Px(PersonalUISizes::ESize::Outline, Step);
		TestEqual(At + TEXT("the box 350 by 69"), Ground, FIntPoint(Css(350.f, Step), Css(69.f, Step)));
		TestEqual(At + TEXT("the frame around it"), L.Size, Ground + FIntPoint(4 * One, 4 * One));
		const int32 F = L.Frame;
		const int32 Mid = F + Css(65.f, Step);
		for (int32 G = 0; G < NumGems; ++G)
		{
			TestEqual(At + FString::Printf(TEXT("gem %d at 65 + %g, 6"), G, 12.f + 32.f * G), L.Gems[G].Min, FIntPoint(Mid + Css(12.f + 32.f * G, Step), F + Css(6.f, Step)));
		}
		TestEqual(At + TEXT("the hand at 65 + 0, 38"), L.Use.Min, FIntPoint(Mid, F + Css(38.f, Step)));
		TestEqual(At + TEXT("the glass at 65 + 188, 36"), L.Examine.Min, FIntPoint(Mid + Css(188.f, Step), F + Css(36.f, Step)));
		TestEqual(At + TEXT("the meter at 65 + 27, 52, 157 by 11"), L.Meter, FIntRect(Mid + Css(27.f, Step), F + Css(52.f, Step), Mid + Css(27.f, Step) + Css(157.f, Step), F + Css(52.f, Step) + Css(11.f, Step)));
		TestEqual(At + TEXT("the name at 65 + 27, 36 (42 alone), 157 wide"), FString::Printf(TEXT("%s %s"), *L.NameWithMeter.ToString(), *L.NameAlone.ToString()),
			FString::Printf(TEXT("%s %s"), *FIntRect(Mid + Css(27.f, Step), F + Css(36.f, Step), Mid + Css(27.f, Step) + Css(157.f, Step), F + Css(36.f, Step) + Css(16.f, Step)).ToString(),
				*FIntRect(Mid + Css(27.f, Step), F + Css(42.f, Step), Mid + Css(27.f, Step) + Css(157.f, Step), F + Css(42.f, Step) + Css(16.f, Step)).ToString()));
		TestEqual(At + TEXT("the stance's area 0 to 65, the full height"), L.Stance, FIntRect(F, F, Mid, F + Ground.Y));
		TestEqual(At + TEXT("the pack's area 275 to the end"), L.Pack, FIntRect(Mid + Css(210.f, Step), F, F + Ground.X, F + Ground.Y));
		TestEqual(At + TEXT("a gem's middle is that gem"), PartAt(L, L.Gems[2].Min + L.Gems[2].Size() / 2), EPart::Gem2);
		TestEqual(At + TEXT("the hand's middle is the hand"), PartAt(L, L.Use.Min + L.Use.Size() / 2), EPart::Use);
		TestEqual(At + TEXT("the dove is the stance"), PartAt(L, FIntPoint(F + Css(20.f, Step), F + Css(20.f, Step))), EPart::Stance);
		TestEqual(At + TEXT("the bag is the pack"), PartAt(L, FIntPoint(F + Css(320.f, Step), F + Css(40.f, Step))), EPart::Pack);
		TestEqual(At + TEXT("the name's place is no part"), PartAt(L, FIntPoint(F + Css(160.f, Step), F + Css(45.f, Step))), EPart::None);
	}
	PersonalUIScale::SetTestStep(100);

	// The ground for each combat mode, held, and the Backpack.
	TestEqual(TEXT("peace"), GroundName(int32(ACECombatMode::NonCombat), false, false), FName(TEXT("toolbar_ground_peace_closed")));
	TestEqual(TEXT("melee"), GroundName(int32(ACECombatMode::Melee), false, false), FName(TEXT("toolbar_ground_melee_closed")));
	TestEqual(TEXT("missile, held, open"), GroundName(int32(ACECombatMode::Missile), true, true), FName(TEXT("toolbar_ground_missile_pressed_open")));
	TestEqual(TEXT("magic, open"), GroundName(int32(ACECombatMode::Magic), false, true), FName(TEXT("toolbar_ground_magic_open")));
	for (const TCHAR* Stance : {TEXT("peace"), TEXT("melee"), TEXT("missile"), TEXT("magic")})
	{
		for (const TCHAR* Held : {TEXT(""), TEXT("_pressed")})
		{
			for (const TCHAR* Pack : {TEXT("closed"), TEXT("open")})
			{
				const FName Name(FString::Printf(TEXT("toolbar_ground_%s%s_%s"), Stance, Held, Pack));
				TestTrue(FString::Printf(TEXT("the manifest has %s"), *Name.ToString()), FPersonalUIStyle::Get().HasPiece(Name));
			}
		}
	}

	FToolbarWorld World;
	const TSharedRef<SPersonalUITargetToolbar> W = SNew(SPersonalUITargetToolbar);
	for (const int32 Mode : {int32(ACECombatMode::NonCombat), int32(ACECombatMode::Melee), int32(ACECombatMode::Missile), int32(ACECombatMode::Magic)})
	{
		World.Mode = Mode;
		TestEqual(FString::Printf(TEXT("mode %d: the bar's ground"), Mode), W->GetGroundName(), GroundName(Mode, false, false));
		const int32 Before = World.Did.Num();
		Click(EPart::Stance);
		TestTrue(FString::Printf(TEXT("mode %d: a click is retail's stance button"), Mode), World.Did.Num() == Before + 1 && World.Last() == TEXT("stance"));
	}
	{
		const TSharedRef<SPersonalUITargetToolbar> Held = SNew(SPersonalUITargetToolbar).ForcePart(EPart::Stance).ForceLook(EPersonalUIPressLook::Held);
		World.Mode = int32(ACECombatMode::NonCombat);
		TestEqual(TEXT("the stance held: retail's pressed picture"), Held->GetGroundName(), FName(TEXT("toolbar_ground_peace_pressed_closed")));
	}
	// The ammo count shows only with ammo (retail writes it on its missile button).
	World.Mode = int32(ACECombatMode::Missile);
	World.Ammo = 37;
	W->Sync();
	TestTrue(TEXT("the ammo count is drawn"), PersonalUITargetToolbar::Describe().Contains(TEXT("ammo 37")));
	World.Ammo = 0;

	// The gems: open, a second click closes, on while open; World and Settings drawn disabled and doing nothing.
	for (int32 G = 0; G < NumGems; ++G)
	{
		const FString Name = GemSection(G);
		const int32 Before = World.Did.Num();
		Click(GemPart(G));
		if (G >= 4)
		{
			TestTrue(Name + TEXT(": disabled, does nothing"), World.Did.Num() == Before && !IsSectionOpen(G));
			TestEqual(Name + TEXT(": drawn disabled"), GemBodyName(false, W->LookOf(GemPart(G)), IsGemEnabled(G)), FName(TEXT("gem_xs_disabled")));
			continue;
		}
		TestTrue(Name + TEXT(": a click opens it"), World.Last() == FString::Printf(TEXT("gem %d"), G) && IsSectionOpen(G));
		TestEqual(Name + TEXT(": on while open"), GemBodyName(IsSectionOpen(G), EPersonalUIPressLook::Ready, true), FName(TEXT("gem_xs_on")));
		TestEqual(Name + TEXT(": the on symbol"), GemSymbolName(G, true), FName(*FString::Printf(TEXT("sym_%s_xs_on"), GemSymbol(G))));
		Click(GemPart(G));
		TestTrue(Name + TEXT(": a second click closes it"), !IsSectionOpen(G));
		TestEqual(Name + TEXT(": off"), GemBodyName(IsSectionOpen(G), EPersonalUIPressLook::Ready, true), FName(TEXT("gem_xs_off")));
	}
	TestEqual(TEXT("the gems' order"), FString::Printf(TEXT("%s %s %s %s %s %s"), GemSection(0), GemSection(1), GemSection(2), GemSection(3), GemSection(4), GemSection(5)),
		FString(TEXT("Community Spells Character Shortcut Menu World Settings")));
	// Tooltips: the section's name; the hand and the glass.
	W->ShowTipFor(EPart::Gem1);
	TestEqual(TEXT("a gem's tooltip: its section"), W->GetOpenTip(), FString(TEXT("Spells")));
	W->ShowTipFor(EPart::Use);
	TestEqual(TEXT("the hand's tooltip"), W->GetOpenTip(), FString(TEXT("Use Selected Object")));
	W->ShowTipFor(EPart::Examine);
	TestEqual(TEXT("the glass's tooltip"), W->GetOpenTip(), FString(TEXT("Examine Selected Object")));
	// 2026-11-29: the pack picture's tooltip.
	W->ShowTipFor(EPart::Pack);
	TestEqual(TEXT("the pack picture's tooltip"), W->GetOpenTip(), FString(TEXT("Main Pack Window")));
	W->CloseTip();

	// The hand and the glass, with and without a selection.
	PersonalUITargetBar::SetSelectionForTests(FPersonalUITargetSelection());
	Click(EPart::Use);
	TestEqual(TEXT("the hand with nothing selected: the use cursor"), World.Last(), FString(TEXT("use cursor")));
	Click(EPart::Examine);
	TestEqual(TEXT("the glass with nothing selected: the examine cursor"), World.Last(), FString(TEXT("examine cursor")));
	PersonalUITargetBar::SetSelectionForTests(TargetOf(0x70000010, TEXT("Young Mosswart"), 0.62f));
	Click(EPart::Use);
	TestEqual(TEXT("the hand with a selection: used"), World.Last(), FString(TEXT("use selected")));
	Click(EPart::Examine);
	TestEqual(TEXT("the glass with a selection: examined"), World.Last(), FString(TEXT("examine selected")));
	for (const EPart Part : {EPart::Use, EPart::Examine})
	{
		const TSharedRef<SPersonalUITargetToolbar> Held = SNew(SPersonalUITargetToolbar).ForcePart(Part).ForceLook(EPersonalUIPressLook::Held);
		TestEqual(FString::Printf(TEXT("%s held: the pressed picture"), PartName(Part)), Held->LookOf(Part), EPersonalUIPressLook::Held);
	}

	// The name and the meter.
	float Share = 0.f;
	PersonalUITargetBar::SetSelectionForTests(FPersonalUITargetSelection());
	W->Sync();
	TestTrue(TEXT("nothing selected: no name, no meter"), W->GetShownName().IsEmpty() && !W->GetNameBox() && MeterFor(Share) == EMeter::None);
	PersonalUITargetBar::SetSelectionForTests(TargetOf(0x70000030, TEXT("Iron Door")));
	W->Sync();
	TestTrue(TEXT("a thing with neither: the name alone"), W->GetShownName() == TEXT("Iron Door") && W->GetMeter() == EMeter::None);
	PersonalUITargetBar::SetSelectionForTests(TargetOf(0x70000010, TEXT("Young Mosswart"), 0.62f));
	W->Sync();
	TestTrue(TEXT("a creature: the health meter at its share"), W->GetMeter() == EMeter::Health && FMath::IsNearlyEqual(W->GetMeterShare(), 0.62f));
	PersonalUITargetBar::SetSelectionForTests(ManaTargetOf(0x80001010, TEXT("Orb of the Ironsea"), 0.74f));
	W->Sync();
	TestTrue(TEXT("an owned item with mana: the mana meter at its share"), W->GetMeter() == EMeter::Mana && FMath::IsNearlyEqual(W->GetMeterShare(), 0.74f));
	{
		FPersonalUITargetSelection Both = ManaTargetOf(0x70000010, TEXT("Young Mosswart"), 0.5f);
		Both.bShowHealth = true;
		Both.Health = 0.3f;
		PersonalUITargetBar::SetSelectionForTests(Both);
		TestEqual(TEXT("health before mana, as retail's selection field"), MeterFor(Share), EMeter::Health);
		W->Sync();
	}
	const int32 Builds = W->GetBuilds();
	PersonalUITargetBar::SetSelectionForTests(TargetOf(0x70000010, TEXT("Young Mosswart"), 0.2f));
	W->Sync();
	TestEqual(TEXT("a new share builds nothing again"), W->GetBuilds(), Builds);

	// The pack follows the Backpack; a click opens and closes it.
	World.bPackOpen = false;
	World.Mode = int32(ACECombatMode::NonCombat);
	TestEqual(TEXT("the Backpack closed: the closed bag"), W->GetGroundName(), FName(TEXT("toolbar_ground_peace_closed")));
	Click(EPart::Pack);
	TestTrue(TEXT("a click: the Backpack opens, the open bag"), World.bPackOpen && W->GetGroundName() == FName(TEXT("toolbar_ground_peace_open")));
	Click(EPart::Pack);
	TestTrue(TEXT("again: closed"), !World.bPackOpen && W->GetGroundName() == FName(TEXT("toolbar_ground_peace_closed")));

	// A drop on the pack: the bar on screen, the Backpack's drag ending on its bag.
	{
		FActionScene A;
		FPersonalNewInterface::SetActive(true);
		ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
		PersonalUITargetBar::MoveTo(FIntPoint(1100, 700));
		FHitScene Bar(PersonalUITargetBar::Host(), FIntPoint(1600, 1000));
		Bar.Paint();
		const FSlateRect PackRect = PackAbsolute();
		TestTrue(TEXT("the bag's place on the screen"), PackRect.GetArea() > 0.f);
		const FIntPoint OnBag(FMath::RoundToInt(PackRect.GetCenter().X), FMath::RoundToInt(PackRect.GetCenter().Y));
		const int32 I0 = A.ItemAt(Player, 0), I1 = A.ItemAt(Player, 1);
		PersonalUIBackpack::BeginDrag(I0, FVector2D(A.CenterOfSlot(Player, 0)));
		PersonalUIBackpack::DragTo(FVector2D(OnBag));
		TestTrue(TEXT("dragged over the bag: the drag-over picture"), PersonalUIBackpack::DragTarget().bToolbar);
		World.bDragOver = PersonalUIBackpack::DragTarget().bToolbar;
		World.Did.Reset();
		A.Server.Sent.Reset();
		PersonalUIBackpack::DropAt(FVector2D(OnBag));
		TestEqual(TEXT("one item on the bag: retail's drop on its bag (into the main pack)"), World.Last(), FString::Printf(TEXT("main pack 0x%08X x1"), uint32(I0)));
		TestFalse(TEXT("after the drop: no drag-over picture"), PersonalUIBackpack::DragTarget().bToolbar);
		World.bDragOver = false;
		// Several: the Backpack's own rules for the main backpack's place in the column (to its end).
		const int32 PackGuid = Current().Packs[1].Guid;
		PersonalUIBackpack::SetPackOpen(PackGuid, true);
		A.Scene->Paint();
		const int32 P0 = A.ItemAt(PackGuid, 0), P1 = A.ItemAt(PackGuid, 1);
		PersonalUIBackpack::FDropTarget Column;
		Column.Kind = PersonalUIBackpack::EDropKind::Pack;
		Column.Pack = Player;
		Column.Slot = 0;
		const FString Want = StepsOf(PersonalUIBackpack::PlanDrop(Current(), {P0, P1}, Column, A.EnvCopy.Facts).Steps);
		PersonalUIBackpack::Selection().Set({P0, P1});
		World.Did.Reset();
		A.Server.Sent.Reset();
		A.Drag(P0, A.CenterOfSlot(PackGuid, 0), OnBag);
		A.Server.Run();
		TestTrue(FString::Printf(TEXT("several items on the bag: the Backpack's moves for the main backpack's place (%s; wanted %s)"), *StepsOf(A.Server.Sent), *Want),
			World.Did.Num() == 0 && !Want.IsEmpty() && StepsOf(A.Server.Sent) == Want);
		(void)I1;
		PersonalUITargetBar::ResetPlace();
	}

	// The gems and the pack through the real main menu and the takeovers (as the retail toolbar's buttons open them).
	{
		PersonalUITargetToolbar::SetEnvForTests(nullptr);
		const FEnv Live = LiveEnv();
		FEnv Test = Live;
		Test.CombatMode = [] { return int32(ACECombatMode::NonCombat); };
		Test.Ammo = [] { return 0; };
		Test.IsDragOverPack = [] { return false; };
		PersonalUITargetToolbar::SetEnvForTests(&Test);
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.SetScreen(FIntPoint(1600, 1000), 100);
		PersonalUIMenu::RegisterKeys();
		FPersonalNewInterface::SetActive(true);
		ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); PersonalUIMenu::UnregisterKeys(); PersonalUIMenu::CloseAll(TEXT("test")); PersonalUITargetToolbar::SetEnvForTests(&World.Env); };
		// Long check fixes (plan 46): a gem opens its own window and leaves the others as they are, so none is left open from before.
		PersonalUIMenu::CloseAll(TEXT("test"));
		// After-merge build 3: the first three gems open their section; the fourth is the Shortcut Menu's (below).
		for (int32 G = 0; G < 3; ++G)
		{
			const FString Name = GemSection(G);
			TestTrue(Name + TEXT(": available (its takeover)"), IsGemEnabled(G));
			Click(GemPart(G));
			const FString Front = PersonalUIMenu::FrontWindow();
			TestTrue(Name + TEXT(": a window shows the section"), !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == PersonalUIMenu::FindSection(Name) && IsSectionOpen(G));
			Click(GemPart(G));
			TestTrue(Name + TEXT(": a second click closes it"), !IsSectionOpen(G));
		}
		// Long check fixes (plan 46): a gem opens its section on the page it last showed (Spellbook here).
		PersonalUIMenu::SetLastShownPageForTests(PersonalUIMenu::FindSection(TEXT("Spells")), PersonalUIMenu::FindPage(PersonalUIMenu::FindSection(TEXT("Spells")), TEXT("Spellbook")));
		TestEqual(TEXT("Spells opens on the page it last showed, Spellbook"), (Click(EPart::Gem1), PersonalUIMenu::PageOf(PersonalUIMenu::FrontWindow())), PersonalUIMenu::FindPage(PersonalUIMenu::FindSection(TEXT("Spells")), TEXT("Spellbook")));
		Click(EPart::Gem1);
		// After-merge build 3 (gvbz, 2026-12-02): the fourth gem shows and hides the Shortcut Menu: always available, on while it is shown;
		// its tooltip Shortcut Menu, its symbol sym_shortcut_menu_xs; shortcutmenu on the console. It opens no section.
		{
			TestTrue(TEXT("Shortcut Menu gem: available"), IsGemEnabled(ShortcutMenuGem) && ShortcutMenuGem == 3);
			TestTrue(TEXT("Shortcut Menu gem: on while the menu is shown"), PersonalUIShortcutBars::IsMenuShown() && IsSectionOpen(3));
			Click(EPart::Gem3);
			TestTrue(TEXT("Shortcut Menu gem: a click closes the menu, the gem off, no section opened"), !PersonalUIShortcutBars::IsMenuShown() && !IsSectionOpen(3)
				&& PersonalUIMenu::OpenWindows().Num() == 0);
			Click(EPart::Gem3);
			TestTrue(TEXT("Shortcut Menu gem: a second click shows it, the gem on"), PersonalUIShortcutBars::IsMenuShown() && IsSectionOpen(3));
			TestEqual(TEXT("Shortcut Menu gem: its tooltip"), FString(GemSection(3)), FString(TEXT("Shortcut Menu")));
			TestEqual(TEXT("Shortcut Menu gem: its symbol"), GemSymbolName(3, true), FName(TEXT("sym_shortcut_menu_xs_on")));
			TestEqual(TEXT("Shortcut Menu gem: its console name"), FString(PartName(EPart::Gem3)), FString(TEXT("shortcutmenu")));
		}
		// Map build 2: the World gem works like the other gems (its takeover of retail's World panel), opening the Map page; a second
		// click closes it.
		// Long check fixes (plan 46): a gem opens its section on the page it last showed; these two as the test expects them.
		PersonalUIMenu::SetLastShownPageForTests(PersonalUIMenu::FindSection(TEXT("World")), PersonalUIMenu::FindPage(PersonalUIMenu::FindSection(TEXT("World")), TEXT("Map")));
		PersonalUIMenu::SetLastShownPageForTests(PersonalUIMenu::FindSection(TEXT("Settings")), 0);
		TestTrue(TEXT("World: available (its takeover)"), IsGemEnabled(4));
		Click(GemPart(4));
		TestTrue(TEXT("World opens on Map"), IsSectionOpen(4) && PersonalUIMenu::SectionOf(PersonalUIMenu::FrontWindow()) == PersonalUIMenu::FindSection(TEXT("World"))
			&& PersonalUIMenu::PageOf(PersonalUIMenu::FrontWindow()) == PersonalUIMenu::FindPage(PersonalUIMenu::FindSection(TEXT("World")), TEXT("Map")));
		Click(GemPart(4));
		TestTrue(TEXT("World: a second click closes it"), !IsSectionOpen(4) && PersonalUIMenu::OpenWindows().Num() == 0);
		// Stage E5: the Settings gem works like the other gems (its takeover), opening Game Play; a second click closes it.
		TestTrue(TEXT("Settings: available (its takeover)"), IsGemEnabled(5));
		Click(GemPart(5));
		TestTrue(TEXT("Settings opens on Game Play"), IsSectionOpen(5) && PersonalUIMenu::PageOf(PersonalUIMenu::FrontWindow()) == 0);
		Click(GemPart(5));
		TestFalse(TEXT("Settings: a second click closes it"), IsSectionOpen(5));
		// 2026-11-29 (gvbz): the pack picture opens and closes the main pack's pack window, not the Backpack page (ACE.Personal.UI.Toolbar.MainPackWindow).
		const FPersonalUIBackpackSnapshot Inventory = MakeInventory(2);
		PersonalUIBackpack::SetSnapshotForTests(&Inventory);
		const int32 Backpack = PersonalUIMenu::FindSection(TEXT("Backpack"));
		Click(EPart::Pack);
		TestTrue(TEXT("the pack opens the main pack's pack window"), IsPackOpen() && PersonalUIPackWindows::IsOpen(Player));
		TestTrue(TEXT("and not the Backpack page"), PersonalUIMenu::FindShowing(Backpack, INDEX_NONE).IsEmpty());
		Click(EPart::Pack);
		TestFalse(TEXT("and closes it"), IsPackOpen() || PersonalUIPackWindows::IsOpen(Player));
		PersonalUIPackWindows::HideAll();
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
	}

	// The retail toolbar and the combat window (the spell bar, and since stage F run 2 the melee and missile bar): replaced while the
	// new interface is on.
	{
		RegisterReplacedWindows();
		ON_SCOPE_EXIT { UnregisterReplacedWindows(); };
		TestTrue(TEXT("the toolbar is one of the windows the switch hides and shows again"), FPersonalNewInterfaceSwitch::AlwaysShownWindows().Contains(TEXT("RootGameplay_FloatyToolbar_Field"))
			&& FPersonalNewInterface::ReplacedWindows().Contains(TEXT("RootGameplay_FloatyToolbar_Field")));
		FPersonalNewInterface::SetActive(false);
		World.Mode = int32(ACECombatMode::Magic);
		TestFalse(TEXT("the new interface off: the toolbar shown"), FPersonalNewInterface::IsWindowReplaced(TEXT("RootGameplay_FloatyToolbar_Field")));
		TestFalse(TEXT("the new interface off: the spell bar shown"), FPersonalNewInterface::IsWindowReplaced(TEXT("RootGameplay_FloatyCombatPanel_Field")));
		FPersonalNewInterface::SetActive(true);
		TestTrue(TEXT("on: the toolbar hidden"), FPersonalNewInterface::IsWindowReplaced(TEXT("RootGameplay_FloatyToolbar_Field")));
		TestTrue(TEXT("on, magic: the spell bar hidden"), FPersonalNewInterface::IsWindowReplaced(TEXT("RootGameplay_FloatyCombatPanel_Field")));
		World.Mode = int32(ACECombatMode::Melee);
		// Stage F run 2 (2026-11-29): the own combat bar replaces retail's melee and missile bar, so the window is hidden in every mode.
		TestTrue(TEXT("on, melee: the combat bar (the same window) hidden too (stage F run 2)"), FPersonalNewInterface::IsWindowReplaced(TEXT("RootGameplay_FloatyCombatPanel_Field")));
		FPersonalNewInterface::SetActive(false);
		UnregisterReplacedWindows();
		TestFalse(TEXT("unregistered: nothing replaced"), FPersonalNewInterface::ReplacedWindows().Contains(TEXT("RootGameplay_FloatyToolbar_Field")));
	}

	// The Action Deck (2026-11-29): no longer held on; the Shortcut Bars replace it (ACE.Personal.UI.Fixes.DeckWindow tests it off).
	PersonalUITargetBar::SetSelectionForTests(TOptional<FPersonalUITargetSelection>());
	return true;
}

// Pictures (-RenderOffscreen): the four references with toolbar_rects.json at every step (strict at 100%, reported at the others);
// the ground's two gold lines unbroken across the bar (every row of the line equal from the stance picture to the bag, in the baked
// picture and on screen); the hand, the glass and the gems drawn in front of the ground; the name's capitals centered on its line.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIToolbarPicturesTest, "ACE.Personal.UI.Toolbar.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIToolbarPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUITargetToolbar;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("ToolbarPictures.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FString Out = PictureDir() / TEXT("Toolbar");
	TSharedPtr<FJsonObject> Rects;
	{
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/toolbar_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/toolbar_rects.json) are not on this computer: pictures only."));
			Rects.Reset();
		}
	}
	TArray<FString> Summary;
	Summary.Add(TEXT("Picture | step | worst rect (px, piece) | pixels outside the name: mean, share > 24 | sizes"));
	FToolbarWorld World;
	struct FShot
	{
		const TCHAR* Name;
		int32 Mode;
		bool bOpen;
		int32 OnGem;
		FPersonalUITargetSelection Sel;
	};
	const FShot Shots[] = {
		{TEXT("Toolbar_Peace_Creature"), int32(ACECombatMode::NonCombat), false, INDEX_NONE, TargetOf(0x70000010, TEXT("Young Mosswart"), 0.62f)},
		{TEXT("Toolbar_Melee_Nothing_Open"), int32(ACECombatMode::Melee), true, 1, FPersonalUITargetSelection()},
		{TEXT("Toolbar_Missile_Item"), int32(ACECombatMode::Missile), false, INDEX_NONE, TargetOf(0x70000020, TEXT("Peerless Sparking Atlan Sword"))},
		{TEXT("Toolbar_Magic_Mana"), int32(ACECombatMode::Magic), false, INDEX_NONE, ManaTargetOf(0x80001010, TEXT("Orb of the Ironsea"), 0.74f)},
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const int32 M = Css(48.f, Step);
		const FLayoutPx L = Layout(Step);
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		const bool bRef = Rects && Rects->TryGetObjectField(FString::FromInt(Step), StepObject);
		// The bar's pixels to the picture's: its box at the margin.
		auto Local = [M, &L](const FIntRect& R) { return FIntRect(R.Min + FIntPoint(M - L.Frame, M - L.Frame), R.Max + FIntPoint(M - L.Frame, M - L.Frame)); };
		auto Shoot = [&](const FShot& Shot, const FString& FileName, TSharedPtr<SPersonalUITargetToolbar>& OutBar)
		{
			World.Mode = Shot.Mode;
			World.bPackOpen = Shot.bOpen;
			World.Open.Reset();
			if (Shot.OnGem != INDEX_NONE)
			{
				World.Open.Add(Shot.OnGem);
			}
			PersonalUITargetBar::SetSelectionForTests(Shot.Sel);
			SAssignNew(OutBar, SPersonalUITargetToolbar);
			// 2026-11-29: the reference's 48 css px margin is around the box; the frame lies outside it.
			const FIntPoint Size = L.Ground.Size() + FIntPoint(2 * M, 2 * M);
			const TSharedRef<SWidget> Root = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().Padding(float(M - L.Frame), float(M - L.Frame), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)
				[
					SNew(SPersonalUIScaler)[SNew(SBox).WidthOverride(PersonalUIScale::Units(L.Size.X)).HeightOverride(PersonalUIScale::Units(L.Size.Y))[OutBar.ToSharedRef()]]
				];
			Render(Root, Size);
			const FPicture P = Render(Root, Size);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, *FileName), P);
			return P;
		};
		for (const FShot& Shot : Shots)
		{
			TSharedPtr<SPersonalUITargetToolbar> W;
			const FPicture Client = Shoot(Shot, Shot.Name, W);
			const FIntPoint Origin = RectOf(W).Min - FIntPoint(M - L.Frame, M - L.Frame);
			TestEqual(At + TEXT(": ") + Shot.Name + TEXT(": the bar at its place"), Origin, FIntPoint::ZeroValue);
			// 2026-11-29: the reference's bar is the box; the thin line and the dark edge lie outside it.
			TArray<TPair<FString, FIntRect>> Pieces = {{TEXT("bar"), Local(L.Ground)}, {TEXT("ground"), Local(L.Ground)},
				{TEXT("use"), Local(L.Use)}, {TEXT("examine"), Local(L.Examine)}};
			float Share = 0.f;
			const EMeter Meter = MeterFor(Share);
			if (Shot.Sel.bValid)
			{
				Pieces.Add({TEXT("name_box"), Local(Meter != EMeter::None ? L.NameWithMeter : L.NameAlone)});
			}
			if (Meter != EMeter::None)
			{
				Pieces.Add({TEXT("meter"), Local(L.Meter)});
			}
			if (PersonalUIWholePicture::Compared(Step))
			{
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Out / FString::Printf(TEXT("%d/%s"), Step, Shot.Name));
			}
			if (PersonalUIWholePicture::At(Step))
			{
				// Plan 48 fixes: no palette rectangles at this step.
				continue;
			}
			FPicture Reference;
			const TSharedPtr<FJsonObject>* RefObject = nullptr;
			if (!bRef || !(*StepObject)->TryGetObjectField(Shot.Name, RefObject) || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Shot.Name), Reference))
			{
				AddInfo(At + TEXT(": no reference for ") + Shot.Name);
				continue;
			}
			SavePng(Out / FString::Printf(TEXT("%d/%s_pair.png"), Step, Shot.Name), Pair(Reference, Client));
			double Worst = 0.0;
			FString WorstPiece;
			auto Compare = [&](const FString& Key, const FIntRect& C, const FRefRect& R)
			{
				const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - R.X), FMath::Abs(C.Min.Y - R.Y)), FMath::Max(FMath::Abs(C.Width() - R.W), FMath::Abs(C.Height() - R.H)));
				if (Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Key;
				}
				const FString Text = FString::Printf(TEXT("%s: %s %s within 1 px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, Shot.Name, *Key,
					C.Min.X, C.Min.Y, C.Width(), C.Height(), R.X, R.Y, R.W, R.H);
				TestTrue(Text, Largest <= (Step == 100 ? 0.5 : 1.0));
			};
			for (const TPair<FString, FIntRect>& Piece : Pieces)
			{
				const TArray<FRefRect> R = RefRects(*RefObject, Piece.Key);
				if (TestTrue(At + TEXT(": the reference has ") + Piece.Key, R.Num() == 1))
				{
					Compare(Piece.Key, Piece.Value, R[0]);
				}
			}
			// The gems: their rectangles, on and disabled as the reference.
			const TArray<TSharedPtr<FJsonValue>>* Gems = nullptr;
			if (TestTrue(At + TEXT(": the reference has the gems"), (*RefObject)->TryGetArrayField(TEXT("gems"), Gems) && Gems->Num() == NumGems))
			{
				for (int32 G = 0; G < NumGems; ++G)
				{
					const TSharedPtr<FJsonObject> Gem = (*Gems)[G]->AsObject();
					const TArray<TSharedPtr<FJsonValue>>& R = Gem->GetArrayField(TEXT("rect"));
					Compare(FString::Printf(TEXT("gem %s"), GemSection(G)), Local(L.Gems[G]), FRefRect{R[0]->AsNumber(), R[1]->AsNumber(), R[2]->AsNumber(), R[3]->AsNumber()});
					TestEqual(At + TEXT(": ") + Shot.Name + TEXT(": ") + GemSection(G) + TEXT(" on as the reference"), IsGemEnabled(G) && IsSectionOpen(G), Gem->GetBoolField(TEXT("on")));
					TestEqual(At + TEXT(": ") + Shot.Name + TEXT(": ") + GemSection(G) + TEXT(" disabled as the reference"), !IsGemEnabled(G), Gem->GetBoolField(TEXT("disabled")));
				}
			}
			// Pixels, leaving out the name's text (another font engine).
			TArray<FIntRect> Skip;
			if (Shot.Sel.bValid)
			{
				const FIntRect Box = Local(Meter != EMeter::None ? L.NameWithMeter : L.NameAlone);
				Skip.Add(FIntRect(Box.Min - FIntPoint(2, 2), Box.Max + FIntPoint(2, 3)));
			}
			double Sum = 0;
			int64 Count = 0, Over = 0;
			for (int32 Y = 0; Y < FMath::Min(Client.H, Reference.H); ++Y)
			{
				for (int32 X = 0; X < FMath::Min(Client.W, Reference.W); ++X)
				{
					if (Skip.ContainsByPredicate([X, Y](const FIntRect& R) { return R.Contains(FIntPoint(X, Y)); }))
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
			const double Mean = Count ? Sum / Count : 0.0, ShareOver = Count ? double(Over) / Count : 0.0;
			Summary.Add(FString::Printf(TEXT("%s | %d | %.2f (%s) | %.2f, %.2f%% | %dx%d, %dx%d"), Shot.Name, Step, Worst, *WorstPiece, Mean, ShareOver * 100.0, Client.W, Client.H, Reference.W, Reference.H));
			AddInfo(Summary.Last());
			TestTrue(At + TEXT(": ") + Shot.Name + TEXT(": the client's size is the reference's"), Client.W == Reference.W && Client.H == Reference.H);
			TestTrue(FString::Printf(TEXT("%s: %s: pixels match the reference (mean %.2f, share > 24 %.2f%%)"), *At, Shot.Name, Mean, ShareOver * 100.0), Mean <= 1.5 && ShareOver <= 0.01);

			// The two gold lines: every row of the line the same from the stance picture to the bag (no join), in the baked picture and
			// on screen (outside the hand and the glass, which are drawn over the bottom line).
			if (Shot.Mode == int32(ACECombatMode::NonCombat) || Shot.Mode == int32(ACECombatMode::Melee))
			{
				FPicture Baked;
				const FString GroundFile = PersonalUITestTextures::Png(GroundName(Shot.Mode, false, Shot.bOpen).ToString(), Step);
				if (TestTrue(At + TEXT(": the ground picture ") + GroundFile, LoadPng(GroundFile, Baked)))
				{
					const int32 X0 = Css(65.f, Step), X1 = Css(275.f, Step), XM = (X0 + X1) / 2;
					auto Diff = [](const FColor& A, const FColor& B) { return FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B)); };
					auto LineRows = [&](bool bTop)
					{
						// The line: the rows from the ground's edge (the frame's inside) to the black inside, at the middle.
						TArray<int32> Rows;
						for (int32 I = 0; I < Css(10.f, Step); ++I)
						{
							const int32 Y = bTop ? I : Baked.H - 1 - I;
							const FColor C = Baked.At(XM, Y);
							if (C.R + C.G + C.B <= 6)
							{
								break;
							}
							Rows.Add(Y);
						}
						return Rows;
					};
					for (const bool bTop : {true, false})
					{
						const TArray<int32> Rows = LineRows(bTop);
						TestTrue(At + FString::Printf(TEXT(": %s: the %s line found, from the ground's edge"), Shot.Name, bTop ? TEXT("top") : TEXT("bottom")),
							Rows.Num() >= 2 && Rows[0] == (bTop ? 0 : Baked.H - 1) && L.Ground.Min == FIntPoint(L.Frame, L.Frame));
						int32 LineWorst = 0, LineWorstScreen = 0;
						FIntPoint WorstAt = FIntPoint::ZeroValue;
						for (const int32 Y : Rows)
						{
							// On screen each row of the line is compared with its own first pixel off the pieces in front (no join).
							TOptional<FColor> RowFirst;
							for (int32 X = X0; X < X1; ++X)
							{
								LineWorst = FMath::Max(LineWorst, Diff(Baked.At(X, Y), Baked.At(XM, Y)));
								const FIntPoint S(M - L.Frame + L.Ground.Min.X + X, M - L.Frame + L.Ground.Min.Y + Y);
								// Off the pieces drawn in front of the line: the hand, the glass, the gems and the meter, each with the shadow
								// baked around it.
								auto Covered = [&](const FIntRect& R, float PadCss, int32 Extra) { const int32 P = FMath::RoundToInt(PadCss * Step / 100.f) + Extra; return FIntRect(Local(R).Min - FIntPoint(P, P), Local(R).Max + FIntPoint(P, P)).Contains(S); };
								bool bCovered = Covered(L.Use, 0.f, 0) || Covered(L.Examine, 0.f, 0) || (Meter != EMeter::None && Covered(L.Meter, 4.f, 0));
								for (int32 G = 0; G < NumGems && !bCovered; ++G)
								{
									bCovered = Covered(L.Gems[G], 14.f, 0);
								}
								if (!bCovered)
								{
									if (!RowFirst.IsSet())
									{
										RowFirst = Client.At(S.X, S.Y);
									}
									if (Diff(Client.At(S.X, S.Y), RowFirst.GetValue()) > LineWorstScreen)
									{
										LineWorstScreen = Diff(Client.At(S.X, S.Y), RowFirst.GetValue());
										WorstAt = FIntPoint(X, Y);
									}
								}
							}
						}
						const FString Line = FString::Printf(TEXT("%s | %d | %s line: %d rows from the edge; across %d..%d the largest step from the middle: %d in the picture; on screen, off the pieces in front, the largest step along the row %d (ground pixel %d,%d)"), Shot.Name, Step,
							bTop ? TEXT("top") : TEXT("bottom"), Rows.Num(), X0, X1, LineWorst, LineWorstScreen, WorstAt.X, WorstAt.Y);
						Summary.Add(Line);
						TestTrue(At + TEXT(": ") + Line, LineWorst <= 2 && LineWorstScreen <= 2);
					}
				}
			}
		}

		// Draw order: the hand, the glass and the gems in front of the ground (their opaque pixels drawn as they are).
		{
			TSharedPtr<SPersonalUITargetToolbar> W;
			const FPicture P = Shoot(Shots[0], TEXT("Toolbar_Order"), W);
			for (const TPair<const TCHAR*, FIntRect>& Each : {TPair<const TCHAR*, FIntRect>(TEXT("toolbar_use"), L.Use), TPair<const TCHAR*, FIntRect>(TEXT("toolbar_examine"), L.Examine)})
			{
				FPicture Piece;
				if (!LoadPng(PersonalUITestTextures::Png(Each.Key, Step), Piece))
				{
					continue;
				}
				int32 Opaque = 0, Same = 0;
				for (int32 Y = 0; Y < Piece.H; ++Y)
				{
					for (int32 X = 0; X < Piece.W; ++X)
					{
						const FColor C = Piece.At(X, Y);
						if (C.A == 255)
						{
							++Opaque;
							const FColor S = P.At(M - L.Frame + Each.Value.Min.X + X, M - L.Frame + Each.Value.Min.Y + Y);
							Same += FMath::Max3(FMath::Abs(C.R - S.R), FMath::Abs(C.G - S.G), FMath::Abs(C.B - S.B)) <= 3 ? 1 : 0;
						}
					}
				}
				const FString Line = FString::Printf(TEXT("%s | %d | in front of the ground: %d of %d opaque pixels drawn as the picture"), Each.Key, Step, Same, Opaque);
				Summary.Add(Line);
				TestTrue(At + TEXT(": ") + Line, Opaque > 0 && Same == Opaque);
			}
			// A gem's body where its symbol does not reach: the gem over the ground.
			FPicture Body;
			if (LoadPng(PersonalUITestTextures::Png(TEXT("gem_xs_off"), Step), Body))
			{
				const int32 Pad = FMath::RoundToInt(14.f * Step / 100.f);
				int32 Opaque = 0, Same = 0;
				for (int32 Y = 0; Y < Body.H; ++Y)
				{
					for (int32 X = 0; X < Body.W; ++X)
					{
						// The ring: opaque, outside the symbol's square (the gem's box less 4 css px).
						const FIntPoint In(X - Pad, Y - Pad);
						const bool bRing = In.X < Css(4.f, Step) || In.Y < Css(4.f, Step) || In.X >= L.Gems[0].Width() - Css(4.f, Step) || In.Y >= L.Gems[0].Height() - Css(4.f, Step);
						if (Body.At(X, Y).A == 255 && bRing)
						{
							++Opaque;
							const FColor C = Body.At(X, Y), S = P.At(M - L.Frame + L.Gems[0].Min.X - Pad + X, M - L.Frame + L.Gems[0].Min.Y - Pad + Y);
							Same += FMath::Max3(FMath::Abs(C.R - S.R), FMath::Abs(C.G - S.G), FMath::Abs(C.B - S.B)) <= 3 ? 1 : 0;
						}
					}
				}
				const FString Line = FString::Printf(TEXT("gem_xs_off | %d | in front of the ground: %d of %d opaque ring pixels drawn as the picture"), Step, Same, Opaque);
				Summary.Add(Line);
				TestTrue(At + TEXT(": ") + Line, Opaque > 0 && Same == Opaque);
			}
		}

		// The name's capitals (HHHH) centered on its line box, with and without a meter.
		for (const bool bMeter : {true, false})
		{
			TSharedPtr<SPersonalUITargetToolbar> W;
			FShot Caps = Shots[0];
			Caps.Sel = bMeter ? TargetOf(0x70000010, TEXT("HHHH"), 0.5f) : TargetOf(0x70000030, TEXT("HHHH"));
			const FPicture P = Shoot(Caps, bMeter ? TEXT("Toolbar_NameCaps_Meter") : TEXT("Toolbar_NameCaps"), W);
			const FIntRect Line = Local(bMeter ? L.NameWithMeter : L.NameAlone);
			const FCaps Measured = MeasureCaps(P, FIntRect(Line.Min.X, Line.Min.Y - Css(2.f, Step), Line.Max.X, Line.Max.Y + Css(1.f, Step)));
			const double Middle = Line.Min.Y + Line.Height() / 2.0;
			TestTrue(At + FString::Printf(TEXT(": the name's capitals centered on its line%s (off %+.2f px)"), bMeter ? TEXT(" over the meter") : TEXT(""), Measured.Middle() - Middle),
				Measured.bFound && FMath::Abs(Measured.Middle() - Middle) <= 0.6);
			Summary.Add(FString::Printf(TEXT("Name capitals%s | %d | off %+.2f px"), bMeter ? TEXT(" (meter)") : TEXT(""), Step, Measured.Middle() - Middle));
		}
		// Looks for the run's sheet: the gems held and hovered, the stance held, the drag-over picture, the ammo count.
		{
			World.Ammo = 0;
			TSharedPtr<SPersonalUITargetToolbar> W;
			for (const TPair<EPart, EPersonalUIPressLook> Look : {TPair<EPart, EPersonalUIPressLook>(EPart::Gem0, EPersonalUIPressLook::Hover), TPair<EPart, EPersonalUIPressLook>(EPart::Gem2, EPersonalUIPressLook::Held),
				TPair<EPart, EPersonalUIPressLook>(EPart::Stance, EPersonalUIPressLook::Held), TPair<EPart, EPersonalUIPressLook>(EPart::Use, EPersonalUIPressLook::Held),
				TPair<EPart, EPersonalUIPressLook>(EPart::Examine, EPersonalUIPressLook::Held), TPair<EPart, EPersonalUIPressLook>(EPart::Pack, EPersonalUIPressLook::Hover)})
			{
				World.Mode = int32(ACECombatMode::NonCombat);
				PersonalUITargetBar::SetSelectionForTests(TargetOf(0x70000010, TEXT("Young Mosswart"), 0.62f));
				SAssignNew(W, SPersonalUITargetToolbar).ForcePart(Look.Key).ForceLook(Look.Value);
				const FIntPoint Size = L.Size + FIntPoint(2 * M, 2 * M);
				const TSharedRef<SWidget> Root = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
					+ SOverlay::Slot().Padding(float(M), float(M), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)
					[SNew(SPersonalUIScaler)[SNew(SBox).WidthOverride(PersonalUIScale::Units(L.Size.X)).HeightOverride(PersonalUIScale::Units(L.Size.Y))[W.ToSharedRef()]]];
				Render(Root, Size);
				SavePng(Out / FString::Printf(TEXT("%d/Toolbar_Look_%s_%d.png"), Step, PartName(Look.Key), int32(Look.Value)), Render(Root, Size));
			}
			World.Mode = int32(ACECombatMode::Missile);
			World.Ammo = 137;
			TSharedPtr<SPersonalUITargetToolbar> Ammo;
			Shoot(FShot{TEXT("ammo"), int32(ACECombatMode::Missile), false, INDEX_NONE, FPersonalUITargetSelection()}, TEXT("Toolbar_Ammo"), Ammo);
			World.Ammo = 0;
		}
	}
	PersonalUITargetBar::SetSelectionForTests(TOptional<FPersonalUITargetSelection>());
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}

// The pack column's top place (-RenderOffscreen, retail DAT files): the main pack's own symbol drawn as a side pack's icon: the same
// square, and outside both icons the same ground pixels, closed and open (the open block's outline left out), at every step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIToolbarMainPackTest, "ACE.Personal.UI.Toolbar.MainPack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIToolbarMainPackTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	UACEDatSubsystem* Dat = NewObject<UACEDatSubsystem>(NewObject<UGameInstance>());
	if (!Dat->LoadDatDirectory(ACETestDatDirectory()))
	{
		AddInfo(TEXT("No retail DAT files on this computer: skipped."));
		return true;
	}
	FFixture Fixture(TEXT("ToolbarMainPack.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	UACEUIResourceResolver* R = NewObject<UACEUIResourceResolver>();
	R->Initialize(Dat);
	const FPersonalUIBackpackArt GameArt = PersonalUIBackpack::MakeArt([R] { return R; });
	for (const bool bOpen : {false, true})
	{
		const FPersonalUIBackpackIcons Main = GameArt.MainPack(bOpen);
		FPersonalUIBackpackItem PackIcon;
		PackIcon.Guid = 0x80000101;
		PackIcon.ItemType = int32(ACEItemType::Container);
		PackIcon.IconId = 0x06001BAF;
		const FPersonalUIBackpackIcons Side = GameArt.Item(PackIcon);
		TestTrue(FString::Printf(TEXT("%s: the main pack's icon and ground"), bOpen ? TEXT("open") : TEXT("closed")), Main.Icon && Main.Under);
		TestTrue(TEXT("the same ground brush as a side pack (the game's pack ground)"), Main.Under == Side.Under);
	}
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): the pictures skipped."));
		return true;
	}
	TArray<FString> Summary;
	FPicture MainClosed, MainOpen;
	LoadPng(FPersonalUIStyle::DataDir() / TEXT("Icons/mainpack_closed.png"), MainClosed);
	LoadPng(FPersonalUIStyle::DataDir() / TEXT("Icons/mainpack_open.png"), MainOpen);
	TestTrue(TEXT("the two pictures: 32 by 32"), MainClosed.W == 32 && MainClosed.H == 32 && MainOpen.W == 32 && MainOpen.H == 32);
	// The side pack's icon pixels (the game's composite), for its transparent parts.
	FPicture SideIcon;
	{
		UTexture2D* T = R->ResolveItemForeground(0x06001BAFu, 0, 0, false, 0, 0);
		FTexturePlatformData* Data = T ? T->GetPlatformData() : nullptr;
		if (Data && Data->Mips.Num() && T->GetPixelFormat() == PF_B8G8R8A8)
		{
			FTexture2DMipMap& Mip = Data->Mips[0];
			if (const void* Raw = Mip.BulkData.LockReadOnly())
			{
				SideIcon.W = Mip.SizeX;
				SideIcon.H = Mip.SizeY;
				SideIcon.Pixels.SetNumUninitialized(SideIcon.W * SideIcon.H);
				FMemory::Memcpy(SideIcon.Pixels.GetData(), Raw, SideIcon.W * SideIcon.H * 4);
			}
			Mip.BulkData.Unlock();
		}
	}
	TestTrue(TEXT("the side pack's icon pixels"), SideIcon.W == 32);
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		FPersonalUIBackpackSnapshot S = MakeInventory(2);
		for (int32 P = 1; P < S.Packs.Num(); ++P)
		{
			S.Packs[P].Icon.ItemType = int32(ACEItemType::Container);
			S.Packs[P].Icon.IconId = 0x06001BAF;
			S.Packs[P].Icon.UnderlayId = 0;
		}
		FPicture MainWhenClosed, SideWhenClosed;
		for (const bool bOpen : {false, true})
		{
			const TSharedRef<SPersonalUIBackpackPage> Page = SNew(SPersonalUIBackpackPage).Art(GameArt);
			// Open: the main pack's block and the side pack's shown (both with the open outline); closed: neither (another pack's).
			Page->Show(S, bOpen ? TArray<int32>{Player, S.Packs[1].Guid} : TArray<int32>{S.Packs[2].Guid});
			const FIntPoint Size(Css(SPersonalUIBackpackPage::WidthCss, Step), Css(SPersonalUIBackpackPage::HeightCss, Step));
			const TSharedRef<SWidget> Root = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)] + SOverlay::Slot()[SNew(SPersonalUIScaler)[Page]];
			Render(Root, Size);
			const FPicture Shot = Render(Root, Size);
			SavePng(PictureDir() / FString::Printf(TEXT("Toolbar/MainPack/%d/column_%s.png"), Step, bOpen ? TEXT("open") : TEXT("closed")), Shot);
			const FIntRect MainRect = RectOf(Page->GetPackSlot(0)), SideRect = RectOf(Page->GetPackSlot(1));
			TestEqual(At + TEXT(": the same square as a side pack's place"), MainRect.Size(), SideRect.Size());
			SavePng(PictureDir() / FString::Printf(TEXT("Toolbar/MainPack/%d/place_%s_main.png"), Step, bOpen ? TEXT("open") : TEXT("closed")), Crop(Shot, MainRect));
			SavePng(PictureDir() / FString::Printf(TEXT("Toolbar/MainPack/%d/place_%s_side.png"), Step, bOpen ? TEXT("open") : TEXT("closed")), Crop(Shot, SideRect));
			// The icon square: the slot less 2 css px each side, as SPersonalUIItemSlot draws ground and icon.
			const int32 Inset = Css(2.f, Step);
			const FIntRect Square(FIntPoint(Inset, Inset), MainRect.Size() - FIntPoint(Inset, Inset));
			// 2026-11-29 (gvbz): the main pack's icon is always the closed picture.
			const FPicture& MainIcon = MainClosed;
			int32 Compared = 0, Differ = 0;
			for (int32 Y = Square.Min.Y; Y < Square.Max.Y; ++Y)
			{
				for (int32 X = Square.Min.X; X < Square.Max.X; ++X)
				{
					// The icon pixel under this screen pixel (nearest), transparent in both icons: only the ground shows.
					const int32 IX = FMath::Clamp((X - Square.Min.X) * 32 / FMath::Max(1, Square.Width()), 0, 31);
					const int32 IY = FMath::Clamp((Y - Square.Min.Y) * 32 / FMath::Max(1, Square.Height()), 0, 31);
					bool bClear = true;
					for (int32 DY = -1; DY <= 1 && bClear; ++DY)
					{
						for (int32 DX = -1; DX <= 1 && bClear; ++DX)
						{
							const int32 NX = FMath::Clamp(IX + DX, 0, 31), NY = FMath::Clamp(IY + DY, 0, 31);
							bClear = MainIcon.At(NX, NY).A == 0 && SideIcon.At(NX, NY).A == 0;
						}
					}
					if (!bClear)
					{
						continue;
					}
					++Compared;
					const FColor A = Shot.At(MainRect.Min.X + X, MainRect.Min.Y + Y), B = Shot.At(SideRect.Min.X + X, SideRect.Min.Y + Y);
					Differ += FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B)) > 2 ? 1 : 0;
				}
			}
			const FString Line = FString::Printf(TEXT("%d | %s | the place %dx%d, the side pack's %dx%d; ground pixels outside both icons: %d compared, %d differ"), Step,
				bOpen ? TEXT("open") : TEXT("closed"), MainRect.Width(), MainRect.Height(), SideRect.Width(), SideRect.Height(), Compared, Differ);
			Summary.Add(Line);
			AddInfo(Line);
			TestTrue(At + TEXT(": ") + Line, Compared > 0 && Differ == 0);
			// 2026-11-29: selected (its block open) the main pack has the blue marker as the side pack: the pixels that change from not
			// selected to selected are the same as the side pack's (the marker), and its icon is the closed picture in both states.
			const FPicture MainPlace = Crop(Shot, MainRect), SidePlace = Crop(Shot, SideRect);
			if (!bOpen)
			{
				MainWhenClosed = MainPlace;
				SideWhenClosed = SidePlace;
			}
			else if (MainWhenClosed.W == MainPlace.W && SideWhenClosed.W == SidePlace.W)
			{
				auto Far = [](FColor U, FColor V) { return FMath::Max3(FMath::Abs(U.R - V.R), FMath::Abs(U.G - V.G), FMath::Abs(U.B - V.B)) > 2; };
				int32 Changed = 0, SideChanged = 0, MaskDiffer = 0, IconCount = 0, IconDiffer = 0;
				const FIntRect Inner(Square.Min + FIntPoint(Inset, Inset), Square.Max - FIntPoint(Inset, Inset));
				for (int32 Y = 0; Y < MainPlace.H; ++Y)
				{
					for (int32 X = 0; X < MainPlace.W; ++X)
					{
						const bool bMain = Far(MainPlace.At(X, Y), MainWhenClosed.At(X, Y)), bSide = Far(SidePlace.At(X, Y), SideWhenClosed.At(X, Y));
						Changed += bMain ? 1 : 0;
						SideChanged += bSide ? 1 : 0;
						MaskDiffer += bMain != bSide ? 1 : 0;
						if (Inner.Contains(FIntPoint(X, Y)))
						{
							++IconCount;
							IconDiffer += bMain ? 1 : 0;
						}
					}
				}
				const FString Marker = FString::Printf(TEXT("%d | selected | the marker: %d px changed (the side pack's %d), %d not where the side pack's changed; the icon's middle: %d px, %d changed"),
					Step, Changed, SideChanged, MaskDiffer, IconCount, IconDiffer);
				Summary.Add(Marker);
				AddInfo(Marker);
				TestTrue(At + TEXT(": ") + Marker, Changed > 0 && SideChanged > 0 && MaskDiffer == 0 && IconCount > 0 && IconDiffer == 0);
			}
		}
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(PictureDir() / TEXT("Toolbar/MainPack/Summary.txt")));
	return true;
}

// 2026-11-28, fixes from the in-game checks (5): Interface Scale changed while a pack window is open: the window is made again at the
// new step at once (its slot host, every slot's place and size, the layout), 100 -> 120 -> 100, the same window.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowStepChangeTest, "ACE.Personal.UI.PackWindow.StepChange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowStepChangeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("PackWindowStepChange.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	FPersonalUIBackpackSnapshot S = MakeInventory(2);
	S.Packs[1].Items.Reset();
	for (int32 I = 0; I < 10; ++I)
	{
		S.Packs[1].Items.Add(Item(0x80004500 + I, TEXT("Gem")));
	}
	const int32 A = S.Packs[1].Guid;
	PersonalUIBackpack::SetSnapshotForTests(&S);
	PersonalUIPackWindows::HideAll();
	D.Options = FPersonalUIDeskOptions();
	auto ScreenAt = [](int32 Step) { return FIntPoint(Css(1600.f, Step), Css(1000.f, Step)); };
	PersonalUIScale::SetTestStep(100);
	D.SetScreen(ScreenAt(100), 100);
	FPersonalUIWindowSaved Saved;
	Saved.bHasSize = true;
	Saved.Steps = FIntPoint(4, 3);
	OpenPacks().SetPackWindowState(A, Saved);
	PersonalUIPackWindows::Open(A, EPersonalUIPressLook::Ready);
	const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(A);
	if (!TestTrue(TEXT("The pack window"), W.IsValid()))
	{
		return false;
	}
	auto Check = [&](int32 Step)
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		W->Tick(FGeometry(), 0.0, 0.f);
		TestTrue(At + TEXT(": the same window, still open"), PersonalUIPackWindows::Find(A) == W);
		TestEqual(At + TEXT(": its slots' host at the step"), W->GetHost()->Step, Step);
		TestEqual(At + TEXT(": its layout kept (4 across)"), W->GetLayout().X, 4);
		const int32 SlotPx = PersonalUISizes::Px(PersonalUISizes::ESize::ItemSlot, Step);
		const int32 Pitch = SlotPx + PersonalUISizes::Px(PersonalUISizes::ESize::Space1, Step);
		const TSharedPtr<SPersonalUIPxCanvas> Grid = W->GetGrid();
		int32 Wrong = 0;
		for (int32 I = 0; Grid && I < W->NumSlots(); ++I)
		{
			const FIntRect R = Grid->RectAtWidth(I, Grid->GetSizePx().X);
			const FIntPoint Want((I % 4) * Pitch, (I / 4) * Pitch);
			Wrong += (R.Width() != SlotPx || R.Height() != SlotPx || R.Min != Want || !W->GetSlot(I).IsValid()) ? 1 : 0;
		}
		TestEqual(At + FString::Printf(TEXT(": every slot (%d) at the step's size (%d px) and place"), W->NumSlots(), SlotPx), Wrong, 0);
		const FIntPoint Inside = PersonalUIPackWindows::StepsInsidePx(Step, W->GetLayout(), W->NumSlots());
		TestEqual(At + TEXT(": the window's size at the step"), D.Rect(PersonalUIPackWindows::IdFor(A)).Size(), Inside + FIntPoint(2 * PersonalUIPackWindows::FramePx(Step), 2 * PersonalUIPackWindows::FramePx(Step)));
		const int32 Rows = W->GetLayout().Y;
		TestEqual(At + TEXT(": the slot area's height at the step"), W->GetSlotAreaPx().Height(), Rows * SlotPx + (Rows - 1) * PersonalUISizes::Px(PersonalUISizes::ESize::Space1, Step));
	};
	Check(100);
	const int32 Built = W->GetSlotsBuilt();
	for (const int32 Step : {120, 100})
	{
		PersonalUIScale::SetTestStep(Step);
		D.SetScreen(ScreenAt(Step), Step);
		Check(Step);
	}
	TestTrue(TEXT("The slots were made again at each change"), W->GetSlotsBuilt() >= Built + 2 * W->NumSlots());
	PersonalUIPackWindows::HideAll();
	PersonalUIBackpack::SetSnapshotForTests(nullptr);
	PersonalUIBackpack::SetArtForTests(nullptr);
	PersonalUIScale::SetTestStep(0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// 2026-11-29 (gvbz, Window_ground_stone.png option C): the stone ground on the pack windows, and the main pack's window from the
// target window.

// Pictures (-RenderOffscreen): a pack window's ground at every step against the model of its layers (PersonalUIStoneGroundCheck.h:
// the Background Color, the main window's stone and grain lined up to the ground's top left, the even 75% shade), Umber and Oxblood
// (the color followed at once), Pack Window Opacity 100, 60 and 20 (it multiplies the whole ground); stone, not a flat color; the
// thin line and the slots solid at every opacity; pinned the same with the head hidden (the ground and the line kept).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowStoneGroundTest, "ACE.Personal.UI.PackWindow.StoneGround",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowStoneGroundTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	using EOpacity = PersonalUIInterfaceLook::EOpacity;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("PackStoneGround.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	const int32 OldOpacity = PersonalUIInterfaceLook::GetOpacity(EOpacity::PackWindow), OldBackground = PersonalUIInterfaceLook::GetBackground();
	ON_SCOPE_EXIT
	{
		PersonalUIInterfaceLook::SetOpacity(EOpacity::PackWindow, OldOpacity);
		PersonalUIInterfaceLook::SetBackground(OldBackground);
		PersonalUIPackWindows::HideAll();
		PersonalUIScale::SetTestStep(0);
	};
	const FString Out = PictureDir() / TEXT("StoneGround");
	TArray<FString> Summary;
	Summary.Add(TEXT("Pack window | step | pinned | color | opacity | result"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	FPersonalUIBackpackSnapshot S = MakeInventory(1);
	const FColor Under(0x30, 0x30, 0x34);
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUIStoneGroundCheck::FTiles Tiles;
		if (!TestTrue(At + TEXT(": the stone and grain tiles"), Tiles.Load(Step)))
		{
			continue;
		}
		const FIntPoint Screen(Css(700.f, Step), Css(400.f, Step));
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		PersonalUIBackpack::SetSnapshotForTests(&S);
		PersonalUIPackWindows::HideAll();
		D.Options = FPersonalUIDeskOptions();
		D.SetScreen(Screen, Step);
		const int32 Pack = S.Packs[1].Guid;
		const FString Id = PersonalUIPackWindows::IdFor(Pack);
		FPersonalUIWindowSaved Saved;
		Saved.bHasSize = true;
		Saved.Steps = FIntPoint(8, 3);
		OpenPacks().SetPackWindowState(Pack, Saved);
		PersonalUIPackWindows::Open(Pack, EPersonalUIPressLook::Ready);
		D.MoveTo(Id, FIntPoint(Css(40.f, Step), Css(40.f, Step)));
		const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Pack);
		if (!TestTrue(At + TEXT(": the window"), W.IsValid()))
		{
			continue;
		}
		const int32 One = PersonalUISizes::Px(PersonalUISizes::ESize::Outline, Step);
		const FColor Want = PersonalUIPaint::ThinLine().ToFColor(true);
		// 2026-11-30 (gvbz, audit): not pinned only (a pack window has no Pin).
		for (const bool bPinned : {false})
		{
			TMap<int32, FColor> SlotAt100;
			for (const int32 Background : {0, 3})
			{
				for (const int32 Percent : {100, 60, 20})
				{
					PersonalUIInterfaceLook::SetBackground(Background);
					PersonalUIInterfaceLook::SetOpacity(EOpacity::PackWindow, Percent);
					Render(Root, Screen);
					const FPicture P = Render(Root, Screen);
					const FString Color = PersonalUIInterfaceLook::BackgroundNames()[Background];
					const FString Where = FString::Printf(TEXT("%s, %s, %s, %d%%"), *At, bPinned ? TEXT("pinned") : TEXT("not pinned"), *Color, Percent);
					const FIntRect Whole = D.Rect(Id);
					// The ground: inside the thin line (1 css px of dark edge, then the line), the tiles from its top left.
					const FIntRect GroundRect(Whole.Min + FIntPoint(2 * One, 2 * One), Whole.Max - FIntPoint(2 * One, 2 * One));
					TArray<FIntRect> Skip;
					// The slots and the head's buttons with their drop shadow (the pictures' pad reaches up to 4 css px out).
					const FIntPoint Pad(Css(4.f, Step), Css(4.f, Step));
					auto Grown = [&Pad](const FIntRect& R) { return FIntRect(R.Min - Pad, R.Max + Pad); };
					for (int32 I = 0; I < 24; ++I)
					{
						Skip.Add(Grown(RectOf(W->GetSlot(I))));
					}
					if (!bPinned)
					{
						Skip.Add(Grown(RectOf(W->GetHead())));
						Skip.Add(Grown(RectOf(W->GetCloseButton())));
					}
					else
					{
						TestFalse(Where + TEXT(": pinned, the head hidden"), PersonalUIWindows::Desk().IsChromeShown(Id) || W->GetCloseButton()->GetVisibility().IsVisible());
					}
					const PersonalUIStoneGroundCheck::FResult R = PersonalUIStoneGroundCheck::Compare(P, GroundRect, GroundRect.Min, Skip, Under,
						PersonalUIInterfaceLook::BackgroundSrgb(Background), Tiles, Percent / 100.f);
					Summary.Add(FString::Printf(TEXT("%d | %s | %s | %d | %s"), Step, bPinned ? TEXT("yes") : TEXT("no"), *Color, Percent, *R.ToString()));
					TestTrue(Where + TEXT(": the stone ground: ") + R.ToString(), R.Count > 1000 && R.Mean <= 1.5 && R.Largest <= 8.0);
					if (Percent == 100)
					{
						// Stone, not flat black: the brightness varies as the model's does.
						TestTrue(Where + FString::Printf(TEXT(": stone, not a flat color (spread %.2f, model %.2f)"), R.Spread, R.ModelSpread),
							R.Spread > 1.0 && FMath::Abs(R.Spread - R.ModelSpread) <= 0.5);
					}
					// The thin line on all four sides, solid at every opacity.
					const FIntPoint Mid((Whole.Min.X + Whole.Max.X) / 2, (Whole.Min.Y + Whole.Max.Y) / 2);
					for (const FIntPoint L : {FIntPoint(Whole.Min.X + One, Mid.Y), FIntPoint(Whole.Max.X - 1 - One, Mid.Y), FIntPoint(Mid.X, Whole.Min.Y + One), FIntPoint(Mid.X, Whole.Max.Y - 1 - One)})
					{
						const FColor C = P.At(L.X, L.Y);
						TestTrue(Where + FString::Printf(TEXT(": the thin line at %d,%d (%d,%d,%d, wanted %d,%d,%d)"), L.X - Whole.Min.X, L.Y - Whole.Min.Y, C.R, C.G, C.B, Want.R, Want.G, Want.B),
							FMath::Abs(C.R - Want.R) <= 3 && FMath::Abs(C.G - Want.G) <= 3 && FMath::Abs(C.B - Want.B) <= 3);
					}
					// The slots solid: a filled slot's middle and an empty one's the same at every opacity and color.
					for (const int32 I : {0, 20})
					{
						const FIntRect Slot = RectOf(W->GetSlot(I));
						const FColor C = P.At((Slot.Min.X + Slot.Max.X) / 2, (Slot.Min.Y + Slot.Max.Y) / 2);
						if (Percent == 100 && Background == 0)
						{
							SlotAt100.Add(I, C);
						}
						else if (const FColor* Was = SlotAt100.Find(I))
						{
							TestTrue(Where + FString::Printf(TEXT(": slot %d solid (%d,%d,%d; at 100%% %d,%d,%d)"), I + 1, C.R, C.G, C.B, Was->R, Was->G, Was->B),
								FMath::Abs(C.R - Was->R) <= 2 && FMath::Abs(C.G - Was->G) <= 2 && FMath::Abs(C.B - Was->B) <= 2);
						}
					}
					if (Percent != 60)
					{
						SavePng(Out / FString::Printf(TEXT("%d/PackWindow_%s_%s_%d.png"), Step, bPinned ? TEXT("Pinned") : TEXT("Default"), *Color.Replace(TEXT(" "), TEXT("")), Percent),
							Crop(P, FIntRect(Whole.Min - FIntPoint(Css(8.f, Step), Css(8.f, Step)), Whole.Max + FIntPoint(Css(8.f, Step), Css(8.f, Step)))));
					}
				}
			}
		}
		PersonalUIWindows::SetPinned(Id, false);
		PersonalUIPackWindows::HideAll();
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("PackWindow_Summary.txt")));
	return true;
}

// The target window's pack picture (2026-11-29, gvbz), through the widget's input path and the live pack windows: a click opens the
// main pack's pack window (its place, size and pin as kept), not the Backpack page; a second click closes it; the picture is the open
// one exactly while that window is open, however it was opened or closed (the picture, the Pack Window gem's toggle, its Close
// button clicked); the Backpack page open leaves it closed; the tooltip.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIToolbarMainPackWindowTest, "ACE.Personal.UI.Toolbar.MainPackWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIToolbarMainPackWindowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUITargetToolbar;
	FFixture Fixture(TEXT("ToolbarMainPackWindow.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIScale::SetTestStep(100);
	const FEnv Live = LiveEnv();
	FEnv Test = Live;
	Test.CombatMode = [] { return int32(ACECombatMode::NonCombat); };
	Test.Ammo = [] { return 0; };
	Test.IsDragOverPack = [] { return false; };
	PersonalUITargetToolbar::SetEnvForTests(&Test);
	const FPersonalUIBackpackSnapshot Inventory = MakeInventory(2);
	PersonalUIBackpack::SetSnapshotForTests(&Inventory);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	D.Options = FPersonalUIDeskOptions();
	const FIntPoint Screen(1600, 1000);
	D.SetScreen(Screen, 100);
	PersonalUIMenu::RegisterKeys();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT
	{
		FPersonalNewInterface::SetActive(false);
		PersonalUIMenu::UnregisterKeys();
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIPackWindows::HideAll();
		PersonalUITargetToolbar::SetEnvForTests(nullptr);
		PersonalUIScale::SetTestStep(0);
	};
	const int32 Backpack = PersonalUIMenu::FindSection(TEXT("Backpack"));
	const FString Id = PersonalUIPackWindows::IdFor(Player);
	// The target window alone, clicked through Slate's path on its pack picture.
	const TSharedRef<SPersonalUITargetToolbar> Bar = SNew(SPersonalUITargetToolbar);
	const FLayoutPx L = Layout(100);
	FHitScene BarScene(SNew(SPersonalUIScaler)[Bar], L.Size);
	const FIntPoint PackPoint = L.Pack.Min + L.Pack.Size() / 2;
	FHitScene DeskScene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
	auto Picture = [&Bar] { return Bar->GetGroundName().ToString(); };
	auto IsOpenPicture = [&Picture] { return Picture().EndsWith(TEXT("_open")); };

	TestFalse(TEXT("closed at the start: the closed picture"), PersonalUIPackWindows::IsOpen(Player) || IsOpenPicture());
	TestTrue(TEXT("a click on the pack picture is the picture's"), BarScene.Click(PackPoint) == StaticCastSharedRef<SWidget>(Bar));
	TestTrue(TEXT("the click opens the main pack's pack window"), PersonalUIPackWindows::IsOpen(Player) && PersonalUIWindows::IsOpen(Id));
	TestTrue(TEXT("not the Backpack page"), PersonalUIMenu::FindShowing(Backpack, INDEX_NONE).IsEmpty());
	TestTrue(FString::Printf(TEXT("the open picture while it is open (%s)"), *Picture()), IsOpenPicture());
	// Its own place and size kept: moved, closed by the picture, opened again. 2026-11-30 (gvbz, audit): it has no Pin.
	D.MoveTo(Id, FIntPoint(300, 200));
	PersonalUIWindows::SetPinned(Id, true);
	TestFalse(TEXT("the main pack's window cannot be pinned"), D.IsPinned(Id));
	const FIntRect Kept = D.Rect(Id);
	BarScene.Click(PackPoint);
	TestFalse(TEXT("a second click closes it"), PersonalUIPackWindows::IsOpen(Player));
	// The pack windows' tick opens the windows kept open for the character: closed by the picture, it is not kept (found in the run).
	PersonalUIPackWindows::Tick();
	TestFalse(TEXT("and it stays closed after the pack windows' tick (the player's close)"), PersonalUIPackWindows::IsOpen(Player));
	TestFalse(TEXT("the closed picture"), IsOpenPicture());
	BarScene.Click(PackPoint);
	TestTrue(TEXT("opened again"), PersonalUIPackWindows::IsOpen(Player) && IsOpenPicture());
	TestEqual(TEXT("its place and size as kept"), D.Rect(Id), Kept);
	TestFalse(TEXT("not pinned"), D.IsPinned(Id));
	// Closed by its own Close button (a click through the desk's path): the picture follows.
	DeskScene.Paint();
	const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Player);
	if (TestTrue(TEXT("the window"), W.IsValid()))
	{
		const FIntRect Close = RectOf(W->GetCloseButton());
		DeskScene.Click(Close.Min + Close.Size() / 2);
		TestFalse(TEXT("closed by its Close button"), PersonalUIPackWindows::IsOpen(Player));
		TestFalse(TEXT("the picture follows: closed"), IsOpenPicture());
	}
	// Opened and closed another way (the Pack Window gem's toggle): the picture follows.
	PersonalUIPackWindows::Toggle(Player);
	TestTrue(TEXT("opened by the gem: the open picture"), PersonalUIPackWindows::IsOpen(Player) && IsOpenPicture());
	PersonalUIPackWindows::Toggle(Player);
	TestFalse(TEXT("closed by the gem: the closed picture"), IsOpenPicture());
	// The Backpack page is not the picture's: it open, the picture stays closed.
	PersonalUIMenu::OpenNew(Backpack, 0, FString(), TEXT("test"));
	TestTrue(TEXT("the Backpack page open (its own way in)"), !PersonalUIMenu::FindShowing(Backpack, INDEX_NONE).IsEmpty());
	TestFalse(TEXT("the Backpack page open: the picture stays closed"), IsOpenPicture());
	PersonalUIMenu::CloseAll(TEXT("test"));
	// The tooltip.
	Bar->ShowTipFor(EPart::Pack);
	TestEqual(TEXT("the tooltip"), Bar->GetOpenTip(), FString(TEXT("Main Pack Window")));
	Bar->CloseTip();
	return true;
}

// The windows' convention (2026-11-30, gvbz: af72b9dd4's drag from anywhere taken back for every piece but the vitals): with the UI
// unlocked the target window moves by its free part (its ground away from the parts); a drag that starts on a part (a gem, the hand,
// the pack or stance picture) is that part's own: the window stays, and released off the part it does nothing; a click on it acts.
// Locked, a plain drag moves nothing; with Quick-show held it moves from anywhere, as before. Through the widget's input path.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIToolbarDragFromPartsTest, "ACE.Personal.UI.Toolbar.DragFromParts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIToolbarDragFromPartsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUITargetToolbar;
	FFixture Fixture(TEXT("ToolbarDragFromParts.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIScale::SetTestStep(100);
	FToolbarWorld World;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	D.Options = FPersonalUIDeskOptions();
	D.SetScreen(FIntPoint(1600, 1000), 100);
	PersonalUITargetBar::ResetPlace();
	ON_SCOPE_EXIT
	{
		PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
		PersonalUITargetBar::ResetPlace();
		PersonalUIScale::SetTestStep(0);
	};
	FHitScene Scene(PersonalUITargetBar::Host(), FIntPoint(1600, 1000));
	Scene.Paint();
	const TSharedPtr<SPersonalUITargetToolbar> Bar = PersonalUITargetBar::Bar();
	if (!TestTrue(TEXT("the target window"), Bar.IsValid()))
	{
		return false;
	}
	const FLayoutPx L = Layout(100);
	auto PartPoint = [&](EPart Part)
	{
		const FIntRect R = PartRect(L, Part);
		return RectOf(Bar).Min + R.Min + R.Size() / 2;
	};
	// The free part: a point of the bar's box (inside its frame) with no part under it, as far from every part as there is.
	FIntPoint FreeLocal(-1, -1);
	{
		int32 Best = -1;
		for (int32 Y = L.Frame + 2; Y < L.Size.Y - L.Frame - 2; ++Y)
		{
			for (int32 X = L.Frame + 2; X < L.Size.X - L.Frame - 2; ++X)
			{
				if (PartAt(L, FIntPoint(X, Y)) != EPart::None)
				{
					continue;
				}
				int32 Room = MAX_int32;
				for (int32 P = int32(EPart::Stance); P <= int32(EPart::Gem5); ++P)
				{
					const FIntRect R = PartRect(L, EPart(P));
					const int32 DX = FMath::Max3(R.Min.X - X, 0, X - R.Max.X), DY = FMath::Max3(R.Min.Y - Y, 0, Y - R.Max.Y);
					Room = FMath::Min(Room, FMath::Max(DX, DY));
				}
				if (Room > Best)
				{
					Best = Room;
					FreeLocal = FIntPoint(X, Y);
				}
			}
		}
		TestTrue(FString::Printf(TEXT("a free point of the target window (%d,%d, %d px from the nearest part)"), FreeLocal.X, FreeLocal.Y, Best), Best >= 2);
	}
	auto FreePoint = [&] { return RectOf(Bar).Min + FreeLocal; };
	auto Drag = [&](FIntPoint From, FIntPoint By)
	{
		Scene.Press(From);
		Scene.Move(From + By / 2);
		Scene.Move(From + By);
		Scene.Release(From + By);
		Scene.Paint();
	};
	D.Options.bUiLocked = false;
	for (const EPart Part : {EPart::Gem1, EPart::Use, EPart::Pack, EPart::Stance})
	{
		const FIntPoint Before = PersonalUITargetBar::RectPx().Min;
		World.Did.Reset();
		World.Open.Reset();
		Drag(PartPoint(Part), FIntPoint(40, 25));
		TestEqual(FString::Printf(TEXT("unlocked: a drag from the %s: the target window stays"), PartName(Part)), PersonalUITargetBar::RectPx().Min, Before);
		TestTrue(FString::Printf(TEXT("unlocked: the %s released off it does nothing (%s)"), PartName(Part), *World.Last()), World.Did.Num() == 0);
	}
	{
		const FIntPoint Before = PersonalUITargetBar::RectPx().Min;
		World.Did.Reset();
		Drag(PartPoint(EPart::Gem1), FIntPoint(1, 0));
		TestTrue(TEXT("unlocked: a click on a gem: the gem acts, the window stays"), World.Last() == TEXT("gem 1") && PersonalUITargetBar::RectPx().Min == Before);
		World.Did.Reset();
		Drag(PartPoint(EPart::Pack), FIntPoint(0, 1));
		TestTrue(TEXT("unlocked: a click on the pack picture: it acts, the window stays"), World.Last() == TEXT("pack") && PersonalUITargetBar::RectPx().Min == Before);
	}
	// A press on the free part starts the bar's move, a press on a part does not (the move itself follows the pointer with the mouse
	// captured, which this rig has no Slate for: TargetBar.Drag moves it frame by frame).
	{
		World.Did.Reset();
		Scene.Press(FreePoint());
		TestTrue(TEXT("unlocked: a press on the free part starts the target window's move"), Bar->IsMoving() && Bar->GetHeld() == EPart::None);
		Scene.Release(FreePoint());
		TestFalse(TEXT("unlocked: the release ends it"), Bar->IsMoving());
		TestEqual(TEXT("unlocked: and no part acts"), World.Did.Num(), 0);
		Scene.Press(PartPoint(EPart::Gem1));
		TestTrue(TEXT("unlocked: a press on a gem is the gem's (held), no move"), !Bar->IsMoving() && Bar->GetHeld() == EPart::Gem1);
		Scene.Release(PartPoint(EPart::Gem1) + FIntPoint(0, 60));
		Scene.Paint();
	}
	D.Options.bUiLocked = true;
	{
		const FIntPoint Before = PersonalUITargetBar::RectPx().Min;
		World.Did.Reset();
		Drag(PartPoint(EPart::Gem1), FIntPoint(40, 0));
		Drag(FreePoint(), FIntPoint(40, 0));
		TestTrue(TEXT("locked: a drag from a gem or the free part does not move the window"), PersonalUITargetBar::RectPx().Min == Before);
		TestEqual(TEXT("locked: and the gem does not act (released off it)"), World.Did.Num(), 0);
		Scene.Press(FreePoint());
		TestFalse(TEXT("locked: a press on the free part starts no move"), Bar->IsMoving());
		Scene.Release(FreePoint());
		D.Options.bQuickShow = true;
		Scene.Press(PartPoint(EPart::Gem1));
		TestTrue(TEXT("Quick-show held: a press on a gem starts the move (unchanged)"), Bar->IsMoving() && Bar->GetHeld() == EPart::None);
		Scene.Release(PartPoint(EPart::Gem1));
		D.Options.bQuickShow = false;
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// 2026-11-30: the main pack's pack window (gvbz, MainPack_window.png version A; the texture README's "The main pack's pack window").

namespace PersonalUIBackpackTests
{
	/** Every pixel of a band of the window's outer edge, as the desk's zones see a press there (pixels from the window's top left). */
	TArray<FIntPoint> EdgePoints(FIntPoint Size, int32 Band)
	{
		TArray<FIntPoint> Out;
		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			for (int32 X = 0; X < Size.X; ++X)
			{
				if (X < Band || Y < Band || X >= Size.X - Band || Y >= Size.Y - Band)
				{
					Out.Add(FIntPoint(X, Y));
				}
			}
		}
		return Out;
	}

	bool IsResizeZone(EPersonalUIZone Zone)
	{
		return Zone != EPersonalUIZone::None && Zone != EPersonalUIZone::Body && Zone != EPersonalUIZone::Move;
	}

	/** The outline a slot shows now (slot_selected: the blue marker; slot_drop: the drop outline). */
	FString MarkerOf(const TSharedPtr<SPersonalUIItemSlot>& Slot)
	{
		return Slot ? Slot->GetOutlineName().ToString() : FString(TEXT("(none)"));
	}

	/** "x y w h" (the json's pack_slots). */
	FRefRect RectFromWords(const FString& Words)
	{
		TArray<FString> Parts;
		Words.ParseIntoArrayWS(Parts);
		FRefRect R;
		if (Parts.Num() == 4)
		{
			R = {FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2]), FCString::Atod(*Parts[3])};
		}
		return R;
	}
}

// The main pack's window through the widgets and the input path (gvbz, 2026-11-30): one fixed size, 8 by 13, at every step (350 by 641
// css px inside at 100%), a saved size ignored, no resize zone on any edge or corner (locked, unlocked, Quick-show) and no resize by
// a drag there, no scrollbar with 0, 50 and 102 items; the packs row: the same packs as the Backpack page's column below the main
// pack, in its order, with the column's tooltips and pieces (same targets, no menu), an empty slot where there is no pack; a click
// opens a pack's own window (its marker), a second click closes it, two open at once, the marker following the window however it was
// opened or closed (the row, its Close button, the Backpack page's Pack Window gem, the console, Escape, a logout); an item dropped on
// a pack in the row goes into it (a full pack takes nothing, a protected item moves as on the column); a pack dragged within the row
// and between the row and the column moves as the column allows; pinned, the row stays and works.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowMainPackTest, "ACE.Personal.UI.PackWindow.MainPack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowMainPackTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("MainPackWindow.json"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FString MainId = PersonalUIPackWindows::IdFor(Player);

	// 1. The size at every step: fixed, a saved size ignored, never sized, never a scrollbar.
	{
		FPersonalUIBackpackSnapshot S = MakeInventory(7);
		PersonalUIBackpack::SetSnapshotForTests(&S);
		ON_SCOPE_EXIT { PersonalUIPackWindows::HideAll(); PersonalUIScale::SetTestStep(0); };
		for (const int32 Step : PersonalUITestSteps::Steps())
		{
			const FString At = FString::Printf(TEXT("%d%%: "), Step);
			PersonalUIScale::SetTestStep(Step);
			D.Options = FPersonalUIDeskOptions();
			D.SetScreen(FIntPoint(Css(1600.f, Step), Css(1200.f, Step)), Step);
			PersonalUIPackWindows::HideAll();
			// A size saved for it (a resize before this change): ignored.
			FPersonalUIWindowSaved Saved;
			Saved.bHasSize = true;
			Saved.Steps = FIntPoint(4, 5);
			OpenPacks().SetPackWindowState(Player, Saved);
			TestTrue(At + TEXT("the main pack's window opens"), PersonalUIPackWindows::Open(Player));
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Player);
			if (!TestTrue(At + TEXT("the window"), W.IsValid()))
			{
				continue;
			}
			TestTrue(At + TEXT("it is the main pack's window"), W->IsMain() && PersonalUIPackWindows::IsMainPack(Player));
			const FIntPoint Inside = PersonalUIPackWindows::MainInsidePx(Step);
			const FIntPoint WantInside(PersonalUISlotGrid::EightWidePx(Step),
				PersonalUISlotGrid::SlotsTopPx(Step) + PersonalUIPackWindows::RowBandPx(Step) + PersonalUISlotGrid::RunPx(13, Step) + PersonalUISlotGrid::PadBottomPx(Step));
			TestEqual(At + TEXT("the inside: 8 slots across with the pads, the head, the row and its line, 13 rows"), Inside, WantInside);
			if (Step == 100)
			{
				TestEqual(At + TEXT("350 by 641 css px at 100%"), Inside, FIntPoint(350, 641));
			}
			TestEqual(At + TEXT("the desk's inside is that, whatever was saved"), D.InsidePx(MainId), Inside);
			TestEqual(At + TEXT("8 by 13"), W->GetLayout(), FIntPoint(8, 13));
			const FPersonalUIWindowSpec* Spec = D.FindSpec(MainId);
			TestTrue(At + TEXT("never sized: no resize edge"), Spec && Spec->Resize == EPersonalUIResize::None && !Spec->ResizesX() && !Spec->ResizesY());
			// No resize zone on any pixel of its edge band, locked, unlocked and with Quick-show held.
			const FIntPoint Whole = D.Rect(MainId).Size();
			const TArray<FIntPoint> Edge = EdgePoints(Whole, Css(8.f, Step));
			for (const int32 Mode : {0, 1, 2})
			{
				D.Options = FPersonalUIDeskOptions();
				D.Options.bUiLocked = Mode != 1;
				D.Options.bQuickShow = Mode == 2;
				int32 Resizing = 0;
				for (const FIntPoint& P : Edge)
				{
					Resizing += IsResizeZone(D.ZoneAt(MainId, P)) ? 1 : 0;
				}
				const TCHAR* ModeName = Mode == 0 ? TEXT("locked") : Mode == 1 ? TEXT("unlocked") : TEXT("Quick-show held");
				TestEqual(At + FString::Printf(TEXT("%s: no resize zone on any of the %d edge pixels"), ModeName, Edge.Num()), Resizing, 0);
				for (const EPersonalUIZone Zone : {EPersonalUIZone::Right, EPersonalUIZone::Bottom, EPersonalUIZone::BottomRight, EPersonalUIZone::Left, EPersonalUIZone::Top, EPersonalUIZone::TopLeft})
				{
					if (D.BeginDrag(MainId, Zone))
					{
						D.DragTo(FIntPoint(Css(84.f, Step), Css(84.f, Step)), false);
						D.EndDrag();
					}
				}
				TestEqual(At + FString::Printf(TEXT("%s: a drag of any edge or corner does not size it"), ModeName), D.Rect(MainId).Size(), Whole);
			}
			D.Options = FPersonalUIDeskOptions();
			// No scrollbar with 0, 50 and 102 items.
			for (const int32 Items : {0, 50, 102})
			{
				S.Packs[0].Items.Reset();
				for (int32 I = 0; I < Items; ++I)
				{
					S.Packs[0].Items.Add(Item(0x80001000 + I, TEXT("Gem")));
				}
				W->Show(S);
				W->Tick(W->GetCachedGeometry(), 0.0, 0.f);
				TestFalse(At + FString::Printf(TEXT("%d items: no scrollbar"), Items), W->IsScrolling() || W->GetScrollBox()->MaxOffsetPx() > 0.f);
				TestEqual(At + FString::Printf(TEXT("%d items: still 8 by 13"), Items), W->GetLayout(), FIntPoint(8, 13));
				TestEqual(At + FString::Printf(TEXT("%d items: still its size"), Items), D.Rect(MainId).Size(), Whole);
			}
			TestEqual(At + TEXT("the slots: 102"), W->NumSlots(), 102);
			// The row: 8 places, the 7 side packs in the column's order, then an empty slot.
			TestEqual(At + TEXT("the packs row: 8 places"), W->NumRowPlaces(), 8);
			bool bSame = true;
			for (int32 R = 0; R < 8; ++R)
			{
				bSame &= W->GetRowPack(R) == (S.Packs.IsValidIndex(R + 1) ? S.Packs[R + 1].Guid : 0);
			}
			TestTrue(At + TEXT("the row's packs are the column's below the main pack, in its order; the 8th place empty"), bSame && W->GetRowPack(7) == 0);
			PersonalUIPackWindows::HideAll();
		}
	}

	// 2. Through the input path on the made-up server: the row against the page's column, clicks, markers, drops and drags.
	FActionScene A;
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); PersonalUIPackWindows::HideAll(); };
	A.Server.S.PackPlaces = 7;
	A.Server.Show();
	A.Scene->Paint();
	const TSharedPtr<SPersonalUIPackWindow> W = OpenPackWindow(A, Player, FIntPoint(1150, 40));
	if (!TestTrue(TEXT("the main pack's window"), W.IsValid()))
	{
		return true;
	}
	auto Snap = [] { return Current(); };
	// The row equals the column: the same packs, tooltips and drop targets (so drops and drags follow the column's rules), the same menu.
	{
		const FPersonalUIBackpackSnapshot Now = Snap();
		const int32 Places = 1 + FMath::Max(Now.PackPlaces, Now.Packs.Num() - 1);
		TestEqual(TEXT("the made-up inventory: 5 side packs, 7 places"), Places, 8);
		for (int32 R = 0; R < 8; ++R)
		{
			const int32 Index = R + 1;
			const TSharedPtr<SPersonalUIItemSlot> Row = W->GetRowPlace(R);
			const TSharedPtr<SPersonalUIItemSlot> Column = A.Page->GetColumnPlace(Index);
			const FString Where = FString::Printf(TEXT("row place %d: "), R + 1);
			if (Index < Now.Packs.Num())
			{
				TestEqual(Where + TEXT("the column's pack"), W->GetRowPack(R), Now.Packs[Index].Guid);
				TestEqual(Where + TEXT("the column's tooltip"), W->GetHost()->TipFor(Row), A.Page->TipFor(Column));
				TestFalse(Where + TEXT("the tooltip is retail's (not empty)"), W->GetHost()->TipFor(Row).IsEmpty());
			}
			else
			{
				TestEqual(Where + TEXT("no pack: an empty slot"), W->GetRowPack(R), 0);
				TestTrue(Where + TEXT("no tooltip"), W->GetHost()->TipFor(Row).IsEmpty());
			}
			const FDropTarget RowTarget = PersonalUIBackpack::TargetAt(FVector2D(A.CenterOf(Row)));
			if (Column)
			{
				const FDropTarget ColumnTarget = PersonalUIBackpack::TargetAt(FVector2D(A.CenterOf(Column)));
				TestTrue(Where + FString::Printf(TEXT("the same drop target as the column's place %d (kind %d, pack %08X, place %d)"), Index, int32(RowTarget.Kind), uint32(RowTarget.Pack), RowTarget.Slot),
					RowTarget.Kind == ColumnTarget.Kind && RowTarget.Pack == ColumnTarget.Pack && RowTarget.Slot == ColumnTarget.Slot);
			}
			else
			{
				TestEqual(Where + TEXT("beyond the character's places: takes nothing"), RowTarget.Kind, EDropKind::None);
			}
			// After-merge build 1 (gvbz, 2026-12-01): as the column, a pack's right click opens its one row (Protect Pack or Unprotect Pack);
			// an empty place or a focus none.
			A.Scene->Click(A.CenterOf(Row), EKeys::RightMouseButton);
			const TSharedPtr<SPersonalUIMenu> RowMenu = W->GetHost()->GetMenu();
			// Second changes: Examine first; a focus has Examine alone (PackMenuRows).
			const TArray<FString> Expected = W->GetRowPack(R) != 0 ? PackMenuRows(W->GetRowPack(R)) : TArray<FString>();
			if (Expected.IsEmpty())
			{
				TestFalse(Where + TEXT("a right click opens no menu (an empty place)"), RowMenu.IsValid() || A.Page->GetMenu().IsValid());
			}
			else
			{
				bool bSame = RowMenu.IsValid() && RowMenu->GetItems().Num() == Expected.Num() && Expected[0] == TEXT("Examine");
				for (int32 I = 0; bSame && I < Expected.Num(); ++I)
				{
					bSame = RowMenu->GetItems()[I].Text == Expected[I];
				}
				TestTrue(Where + TEXT("a right click: Examine first, then ") + FString::Join(Expected, TEXT(", ")), bSame);
			}
			if (W->GetHost()->TipAnchor)
			{
				W->GetHost()->TipAnchor->Close();
			}
		}
	}
	const int32 Pack1 = W->GetRowPack(0), Pack2 = W->GetRowPack(1), Pack3 = W->GetRowPack(2);
	auto Marked = [&W](int32 R) { return MarkerOf(W->GetRowPlace(R)) == TEXT("slot_selected"); };
	auto ClickRow = [&](int32 R) { A.Scene->Click(A.CenterOf(W->GetRowPlace(R))); A.Scene->Paint(); };
	// A click opens its window and marks it; a second click closes it; two at once.
	TestFalse(TEXT("at first no marker"), Marked(0) || Marked(1) || Marked(2));
	ClickRow(2);
	TestTrue(TEXT("a click on the third pack opens its own window"), PersonalUIPackWindows::IsOpen(Pack3));
	TestTrue(TEXT("and marks it (the blue marker)"), Marked(2) && !Marked(0) && !Marked(1));
	TestTrue(TEXT("the main pack's window stays open"), PersonalUIPackWindows::IsOpen(Player));
	ClickRow(2);
	TestFalse(TEXT("a second click closes it"), PersonalUIPackWindows::IsOpen(Pack3));
	TestFalse(TEXT("and the marker goes"), Marked(2));
	PersonalUIPackWindows::Tick();
	TestFalse(TEXT("closed by the row it stays closed (the player's close)"), PersonalUIPackWindows::IsOpen(Pack3));
	ClickRow(0);
	ClickRow(1);
	TestTrue(TEXT("two open at once, each marked"), PersonalUIPackWindows::IsOpen(Pack1) && PersonalUIPackWindows::IsOpen(Pack2) && Marked(0) && Marked(1));
	// The marker follows the window, however it is closed or opened.
	{
		const TSharedPtr<SPersonalUIPackWindow> W1 = PersonalUIPackWindows::Find(Pack1);
		if (W1)
		{
			A.Scene->Click(A.CenterOf(W1->GetCloseButton()));
		}
		A.Scene->Paint();
		TestTrue(TEXT("closed by its Close button: no marker"), !PersonalUIPackWindows::IsOpen(Pack1) && !Marked(0) && Marked(1));
		// The Backpack page's Pack Window gem (its block open first, by a click on the column).
		A.Scene->Click(A.CenterOf(A.Page->GetPackSlot(2)));
		A.Scene->Paint();
		const TSharedPtr<SPersonalUIHeading> Heading = A.Page->GetBlockHeading(Pack2);
		if (TestTrue(TEXT("the second pack's block on the page"), Heading.IsValid() && Heading->GetGems().Num() >= 2))
		{
			A.Scene->Click(A.CenterOf(Heading->GetGems()[1]));
			A.Scene->Paint();
			TestTrue(TEXT("closed by the page's Pack Window gem: no marker"), !PersonalUIPackWindows::IsOpen(Pack2) && !Marked(1));
			A.Scene->Click(A.CenterOf(Heading->GetGems()[1]));
			A.Scene->Paint();
			TestTrue(TEXT("opened by the gem: the marker"), PersonalUIPackWindows::IsOpen(Pack2) && Marked(1));
		}
		IConsoleManager::Get().ProcessUserConsoleInput(TEXT("personal.UI.Pack window 3 0"), *GLog, nullptr);
		A.Scene->Paint();
		TestTrue(TEXT("closed by the console: no marker"), !PersonalUIPackWindows::IsOpen(Pack2) && !Marked(1));
		IConsoleManager::Get().ProcessUserConsoleInput(TEXT("personal.UI.Pack window 3 1"), *GLog, nullptr);
		A.Scene->Paint();
		TestTrue(TEXT("opened by the console: the marker"), PersonalUIPackWindows::IsOpen(Pack2) && Marked(1));
		PersonalUIBackpack::ClearSelection(TEXT("test"));
		PersonalUIWindows::Raise(PersonalUIPackWindows::IdFor(Pack2));
		// 2026-11-30 (gvbz, audit): Escape never closes a pack window (ACE.Personal.UI.Audit.PackWindowNoPin; the key is not sent here: it
		// would close the Backpack page's window, which the rest of this test uses); its Close does.
		TestTrue(TEXT("Escape is not for the pack windows"), PersonalUIPackWindows::MakeSpec(Pack2).bNoEscape && PersonalUIPackWindows::MakeSpec(Player).bNoEscape);
		PersonalUIPackWindows::Close(Pack2, TEXT("close"));
		A.Scene->Paint();
		TestTrue(TEXT("closed by its Close: no marker"), !PersonalUIPackWindows::IsOpen(Pack2) && !Marked(1));
		ClickRow(2);
		TestTrue(TEXT("opened by the row again"), PersonalUIPackWindows::IsOpen(Pack3) && Marked(2));
		PersonalUIPackWindows::Close(Pack3, TEXT("hidden"));
		A.Scene->Paint();
		TestFalse(TEXT("closed as at a logout: no marker"), Marked(2));
	}
	// An item from the main pack dropped on a pack of the row goes into it; a full pack takes nothing; a protected item moves as on the column.
	{
		const int32 Item0 = A.ItemAt(Player, 0);
		const int32 Before = Snap().FindPack(Pack2)->Items.Num();
		A.Drag(Item0, CenterOfWindowSlot(A, W, 0), A.CenterOf(W->GetRowPlace(1)));
		A.Server.Run();
		TestTrue(TEXT("an item dropped on the row's second pack goes into that pack"), Snap().FindPack(Pack2)->Items.Num() == Before + 1
			&& Snap().FindPack(Pack2)->Items.ContainsByPredicate([Item0](const FPersonalUIBackpackItem& It) { return It.Guid == Item0; }));
		// Full: the pack's slots all taken.
		A.Server.S.Packs[A.Server.S.PackIndex(Pack3)].Slots = A.Server.S.FindPack(Pack3)->Items.Num();
		A.Server.Show();
		A.Scene->Paint();
		// The column's rule for a full pack: the move is asked and the server refuses it (it has the pack's room); the row does the same.
		const int32 Item1 = A.ItemAt(Player, 0);
		A.Server.Refuse.Add(Item1);
		auto FullDrop = [&](FIntPoint To)
		{
			const int32 Sent = A.Server.Sent.Num();
			A.Drag(Item1, CenterOfWindowSlot(A, W, 0), To);
			A.Server.Run();
			TArray<FStep> Steps;
			for (int32 I = Sent; I < A.Server.Sent.Num(); ++I)
			{
				Steps.Add(A.Server.Sent[I]);
			}
			return StepsOf(Steps);
		};
		const FString ByRow = FullDrop(A.CenterOf(W->GetRowPlace(2)));
		const FString ByColumn = FullDrop(A.CenterOf(A.Page->GetPackSlot(3)));
		TestEqual(TEXT("a full pack in the row: what the column does (the same move asked)"), ByRow, ByColumn);
		TestFalse(TEXT("a full pack: the move is asked of the server"), ByRow.IsEmpty());
		TestTrue(TEXT("a full pack: the item stays where it was (the server refused)"), FindItem(Snap(), Item1).Pack == Player);
		A.Server.Refuse.Remove(Item1);
		A.Server.S.Packs[A.Server.S.PackIndex(Pack3)].Slots = 24;
		A.Server.Show();
		// Protected: as on the column, a move between packs is not stopped.
		OpenPacks().SetItemProtected(Item1, true);
		A.Drag(Item1, CenterOfWindowSlot(A, W, 0), A.CenterOf(W->GetRowPlace(2)));
		A.Server.Run();
		const bool bRowMoved = Snap().FindPack(Pack3)->Items.ContainsByPredicate([Item1](const FPersonalUIBackpackItem& It) { return It.Guid == Item1; });
		const int32 Item2 = A.ItemAt(Player, 0);
		OpenPacks().SetItemProtected(Item2, true);
		A.Drag(Item2, CenterOfWindowSlot(A, W, 0), A.CenterOf(A.Page->GetPackSlot(3)));
		A.Server.Run();
		const bool bColumnMoved = Snap().FindPack(Pack3)->Items.ContainsByPredicate([Item2](const FPersonalUIBackpackItem& It) { return It.Guid == Item2; });
		TestEqual(TEXT("a protected item dropped on a row pack does what the column does with it"), bRowMoved, bColumnMoved);
		OpenPacks().SetItemProtected(Item1, false);
		OpenPacks().SetItemProtected(Item2, false);
	}
	// A pack dragged within the row and between the row and the column: the column's order rule.
	{
		const int32 Moving = W->GetRowPack(0);
		BeginPackDrag(Moving, FVector2D(A.CenterOf(W->GetRowPlace(0))));
		DragTo(FVector2D(A.CenterOf(W->GetRowPlace(3))));
		A.Scene->Paint();
		TestEqual(TEXT("a pack dragged over the row's fourth place: its drop outline"), MarkerOf(W->GetRowPlace(3)), FString(TEXT("slot_drop")));
		DropAt(FVector2D(A.CenterOf(W->GetRowPlace(3))));
		A.Server.Run();
		A.Scene->Paint();
		TestEqual(TEXT("dragged within the row to the fourth place: it is the fourth side pack"), Snap().PackIndex(Moving), 4);
		TestEqual(TEXT("the row follows the new order"), W->GetRowPack(3), Moving);
		TestEqual(TEXT("and the column too"), A.Page->GetShown().PackIndex(Moving), 4);
		BeginPackDrag(Moving, FVector2D(A.CenterOf(W->GetRowPlace(3))));
		DropAt(FVector2D(A.CenterOf(A.Page->GetPackSlot(1))));
		A.Server.Run();
		A.Scene->Paint();
		TestEqual(TEXT("from the row to the column's first side place"), Snap().PackIndex(Moving), 1);
		BeginPackDrag(Moving, FVector2D(A.CenterOf(A.Page->GetPackSlot(1))));
		DropAt(FVector2D(A.CenterOf(W->GetRowPlace(6))));
		A.Server.Run();
		A.Scene->Paint();
		TestEqual(TEXT("from the column to an empty place of the row: it goes last"), Snap().PackIndex(Moving), Snap().Packs.Num() - 1);
		const int32 Sent = A.Server.Sent.Num();
		BeginPackDrag(Moving, FVector2D(A.CenterOf(W->GetRowPlace(4))));
		DropAt(FVector2D(A.CenterOf(W->GetRowPlace(7))));
		A.Server.Run();
		TestEqual(TEXT("onto a place beyond the character's places: nothing"), A.Server.Sent.Num(), Sent);
		TestFalse(TEXT("the main backpack is not dragged"), BeginPackDrag(Player, FVector2D(A.CenterOf(A.Page->GetPackSlot(0)))));
	}
	// 2026-11-30 (gvbz, audit): no Pin: the head always shows, the row stays and works; the line stays.
	{
		PersonalUIWindows::SetPinned(MainId, true);
		A.Scene->Paint();
		TestFalse(TEXT("no Pin: it cannot be pinned"), PersonalUIWindows::Desk().IsPinned(MainId));
		TestTrue(TEXT("no Pin: the head shows"), W->GetCloseButton()->GetVisibility().IsVisible());
		TestTrue(TEXT("the row shows"), W->GetRow()->GetVisibility().IsVisible() && W->GetLinePx().Width() > 0);
		ClickRow(1);
		TestTrue(TEXT("a click on the row opens a pack's window, marked"), PersonalUIPackWindows::IsOpen(W->GetRowPack(1)) && Marked(1));
		ClickRow(1);
		TestFalse(TEXT("and closes it"), PersonalUIPackWindows::IsOpen(W->GetRowPack(1)));
		TestEqual(TEXT("the row is a drop target"), PersonalUIBackpack::TargetAt(FVector2D(A.CenterOf(W->GetRowPlace(1)))).Kind, EDropKind::Pack);
	}
	// A focus in the row opens no window (a focus has none), as the column opens no block for it.
	{
		A.Server.S.Packs[1].bFocus = true;
		A.Server.Show();
		A.Scene->Paint();
		ClickRow(0);
		TestFalse(TEXT("a focus in the row: no window"), PersonalUIPackWindows::IsOpen(W->GetRowPack(0)));
	}
	return true;
}

// The other pack windows' first size (2026-11-30, gvbz): with no size saved, 8 across and as many rows as the pack holds, no scrollbar
// (24, 18 and 6 slots: 8 by 3, 8 by 3, 8 by 1); a saved size is kept; personal.UI.Pack resetsizes forgets every pack window's saved
// size of this character (the open ones take their first size at once; places and pins stay).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowDefaultSizeTest, "ACE.Personal.UI.PackWindow.DefaultSize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowDefaultSizeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("PackDefaultSize.json"));
	FPersonalUIBackpackSnapshot S = MakeInventory(3);
	S.Packs[2].Slots = 18;
	S.Packs[2].Items.SetNum(FMath::Min(S.Packs[2].Items.Num(), 5));
	S.Packs[3].Slots = 6;
	S.Packs[3].Items.SetNum(FMath::Min(S.Packs[3].Items.Num(), 3));
	PersonalUIBackpack::SetSnapshotForTests(&S);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	ON_SCOPE_EXIT { PersonalUIPackWindows::HideAll(); PersonalUIScale::SetTestStep(0); };
	const FIntPoint Want[] = {FIntPoint(8, 3), FIntPoint(8, 3), FIntPoint(8, 1)};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		D.Options = FPersonalUIDeskOptions();
		D.SetScreen(FIntPoint(Css(1600.f, Step), Css(1000.f, Step)), Step);
		PersonalUIPackWindows::HideAll();
		for (int32 P = 1; P <= 3; ++P)
		{
			const int32 Guid = S.Packs[P].Guid;
			OpenPacks().SetPackWindowState(Guid, FPersonalUIWindowSaved());
			PersonalUIPackWindows::Open(Guid);
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Guid);
			if (!TestTrue(At + TEXT("the window"), W.IsValid()))
			{
				continue;
			}
			W->Tick(W->GetCachedGeometry(), 0.0, 0.f);
			const FString Which = FString::Printf(TEXT("a pack of %d slots"), S.Packs[P].Slots);
			TestEqual(At + Which + TEXT(": first opened 8 across, the rows it holds"), W->GetLayout(), Want[P - 1]);
			TestFalse(At + Which + TEXT(": no scrollbar"), W->IsScrolling());
			TestEqual(At + Which + TEXT(": the desk's inside for that"), D.InsidePx(W->GetWindowId()), PersonalUIPackWindows::StepsInsidePx(Step, Want[P - 1], S.Packs[P].Slots));
			if (Step == 100 && P == 1)
			{
				TestEqual(At + TEXT("24 slots: 350 by 168 css px (PackWindow_Side24)"), D.InsidePx(W->GetWindowId()), FIntPoint(350, 168));
			}
		}
		// A saved size is kept.
		{
			const int32 Guid = S.Packs[1].Guid;
			PersonalUIPackWindows::HideAll();
			FPersonalUIWindowSaved Saved;
			Saved.bHasSize = true;
			Saved.Steps = FIntPoint(5, 5);
			Saved.bHasPlace = true;
			Saved.Place = FVector2D(0.2, 0.2);
			Saved.bPinned = true;
			OpenPacks().SetPackWindowState(Guid, Saved);
			PersonalUIPackWindows::Open(Guid);
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Guid);
			if (W)
			{
				W->Tick(W->GetCachedGeometry(), 0.0, 0.f);
				TestEqual(At + TEXT("a saved size is kept (5 by 5)"), W->GetLayout(), FIntPoint(5, 5));
			}
			PersonalUIPackWindows::Open(S.Packs[2].Guid);
			// resetsizes: every saved size of this character forgotten; places and pins kept; the open ones at their first size at once.
			const FVector2D PlaceBefore = W && D.FindSaved(W->GetWindowId()) ? D.FindSaved(W->GetWindowId())->Place : FVector2D(-1.0, -1.0);
			IConsoleManager::Get().ProcessUserConsoleInput(TEXT("personal.UI.Pack resetsizes"), *GLog, nullptr);
			if (W)
			{
				W->Tick(W->GetCachedGeometry(), 0.0, 0.f);
				TestEqual(At + TEXT("resetsizes: the open window at its first size at once"), W->GetLayout(), FIntPoint(8, 3));
				TestTrue(At + TEXT("resetsizes: its place kept (the share of the room left the desk keeps)"), D.FindSaved(W->GetWindowId()) && D.FindSaved(W->GetWindowId())->Place.Equals(PlaceBefore, 1e-6));
				// 2026-11-30 (gvbz, audit): a saved pinned state is ignored.
				TestFalse(At + TEXT("a saved pinned state is ignored"), D.IsPinned(W->GetWindowId()));
			}
			bool bAnySize = false;
			for (int32 P = 1; P <= 3; ++P)
			{
				const FPersonalUIWindowSaved* State = OpenPacks().PackWindowState(S.Packs[P].Guid);
				bAnySize |= State && State->bHasSize;
			}
			TestFalse(At + TEXT("resetsizes: no saved size left for the character"), bAnySize);
			PersonalUIPackWindows::HideAll();
			PersonalUIPackWindows::Open(Guid);
			if (const TSharedPtr<SPersonalUIPackWindow> Again = PersonalUIPackWindows::Find(Guid))
			{
				Again->Tick(Again->GetCachedGeometry(), 0.0, 0.f);
				TestEqual(At + TEXT("resetsizes: opened again at its first size"), Again->GetLayout(), FIntPoint(8, 3));
			}
		}
	}
	return true;
}

// Pictures (-RenderOffscreen) of the main pack's window and the first size of the other pack windows, against mainpack_rects.json and
// the five references (PackWindow_Main with the third pack's window open, _NoneSelected, _Pinned, PackWindow_Side24, _Side18) at every
// step, strict at 100%; and at every step, not pinned and pinned, the line under the row walked pixel by pixel from the window's thin
// line at its left border to the one at its right: every pixel the thin line's color (no gap), the dark edge under it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowMainPackPicturesTest, "ACE.Personal.UI.PackWindow.MainPackPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowMainPackPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("MainPackPictures.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	using EOpacity = PersonalUIInterfaceLook::EOpacity;
	const int32 OldOpacity = PersonalUIInterfaceLook::GetOpacity(EOpacity::PackWindow), OldBackground = PersonalUIInterfaceLook::GetBackground();
	PersonalUIInterfaceLook::SetOpacity(EOpacity::PackWindow, 100);
	PersonalUIInterfaceLook::SetBackground(0);
	ON_SCOPE_EXIT
	{
		PersonalUIInterfaceLook::SetOpacity(EOpacity::PackWindow, OldOpacity);
		PersonalUIInterfaceLook::SetBackground(OldBackground);
		PersonalUIPackWindows::HideAll();
		PersonalUIScale::SetTestStep(0);
	};
	const FString Out = PictureDir() / TEXT("MainPack");
	TSharedPtr<FJsonObject> Rects;
	{
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/mainpack_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			AddInfo(TEXT("The references (-PersonalUITheme=, Reference/mainpack_rects.json) are not on this computer: pictures only."));
			Rects.Reset();
		}
	}
	TArray<FString> Summary;
	Summary.Add(TEXT("Picture | step | worst rect (px, piece) | pixels outside item icons, pack icons and the name: mean, share > 24 | sizes"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();

	// The made-up inventory as the references: the main pack with 29 items, seven side packs of 24 (the eighth place empty); Side24 a
	// pack of 24 with 8 items, Side18 a pack of 18 with 5.
	FPersonalUIBackpackSnapshot S = MakeInventory(7);
	S.Packs[0].Name = TEXT("Main pack");
	S.Packs[0].Items.SetNum(29);
	for (int32 I = 0; I < 29; ++I)
	{
		S.Packs[0].Items[I] = Item(0x80001000 + I, TEXT("Gem"), 0);
	}
	S.Packs[1].Items.Reset();
	for (int32 I = 0; I < 8; ++I)
	{
		S.Packs[1].Items.Add(Item(0x80002100 + I, TEXT("Gem")));
	}
	S.Packs[2].Slots = 18;
	S.Packs[2].Items.Reset();
	for (int32 I = 0; I < 5; ++I)
	{
		S.Packs[2].Items.Add(Item(0x80002200 + I, TEXT("Gem")));
	}
	const int32 Third = S.Packs[3].Guid;
	struct FShot
	{
		const TCHAR* Name;
		int32 PackIndex;
		bool bPinned;
		bool bThirdOpen;
	};
	const FShot Shots[] = {
		{TEXT("PackWindow_Main"), 0, false, true},
		{TEXT("PackWindow_Main_NoneSelected"), 0, false, false},
		// 2026-11-30 (gvbz, audit): PackWindow_Main_Pinned is not compared any more (the main pack's window has no Pin).
		{TEXT("PackWindow_Side24"), 1, false, false},
		{TEXT("PackWindow_Side18"), 2, false, false},
	};
	const FColor LineColor = PersonalUIPaint::ThinLine().ToFColor(true);
	auto IsLine = [&LineColor](const FColor C) { return FMath::Abs(C.R - LineColor.R) <= 3 && FMath::Abs(C.G - LineColor.G) <= 3 && FMath::Abs(C.B - LineColor.B) <= 3; };

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1300.f, Step), Css(1000.f, Step));
		const int32 M = Css(48.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]]
			+ SOverlay::Slot()[MakeCursorFloat()];
		PersonalUIBackpack::SetSnapshotForTests(&S);
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		const bool bRef = Rects && Rects->TryGetObjectField(FString::FromInt(Step), StepObject);
		const int32 F = PersonalUIPackWindows::FramePx(Step), One = PersonalUISizes::Px(ESize::Outline, Step);

		for (const FShot& Shot : Shots)
		{
			PersonalUIPackWindows::HideAll();
			D.Options = FPersonalUIDeskOptions();
			D.SetScreen(Screen, Step);
			const int32 Pack = S.Packs[Shot.PackIndex].Guid;
			const FString Id = PersonalUIPackWindows::IdFor(Pack);
			// No size saved (the first size), and for the main pack a saved one that is ignored.
			FPersonalUIWindowSaved Saved;
			Saved.bHasSize = Shot.PackIndex == 0;
			Saved.Steps = FIntPoint(5, 4);
			OpenPacks().SetPackWindowState(Pack, Saved);
			if (Shot.bThirdOpen)
			{
				// The third pack's window open (its marker in the row), well away from the picture.
				OpenPacks().SetPackWindowState(Third, FPersonalUIWindowSaved());
				PersonalUIPackWindows::Open(Third, EPersonalUIPressLook::Ready);
				D.MoveTo(PersonalUIPackWindows::IdFor(Third), FIntPoint(Css(700.f, Step), Css(400.f, Step)));
			}
			PersonalUIPackWindows::Open(Pack, EPersonalUIPressLook::Ready);
			D.MoveTo(Id, FIntPoint(M - F, M - F));
			PersonalUIWindows::SetPinned(Id, Shot.bPinned);
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Pack);
			if (!TestTrue(At + TEXT(": the window opened"), W.IsValid()))
			{
				continue;
			}
			const FIntRect WinRect = D.Rect(Id);
			const FIntRect Inside(WinRect.Min + FIntPoint(F, F), WinRect.Max - FIntPoint(F, F));
			const FIntRect Canvas(Inside.Min - FIntPoint(M, M), Inside.Max + FIntPoint(M, M));
			const FPicture Client = Crop(Picture, Canvas);
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Shot.Name);
			SavePng(Base + TEXT(".png"), Client);
			auto Local = [&Canvas](const FIntRect& R) { return FIntRect(R.Min - Canvas.Min, R.Max - Canvas.Min); };
			const bool bMain = Shot.PackIndex == 0;
			TestEqual(At + TEXT(": ") + Shot.Name + TEXT(" by slots"), W->GetLayout(), bMain ? FIntPoint(8, 13) : FIntPoint(8, 3));
			TestFalse(At + TEXT(": ") + Shot.Name + TEXT(": no scrollbar"), W->IsScrolling());

			// The line walked to both borders (the main pack's window, pinned or not).
			if (bMain)
			{
				const FIntRect Line(WinRect.Min + W->GetLinePx().Min, WinRect.Min + W->GetLinePx().Max);
				int32 Gaps = 0, DarkGaps = 0, Walked = 0, MaxDev = 0;
				FString FirstGap;
				for (int32 Y = Line.Min.Y; Y < Line.Max.Y; ++Y)
				{
					// From the window's thin line at its left border (One in from its outer edge) to the one at its right: each pixel the
					// thin line's color, as the border's own line is drawn on that row.
					const FColor Border = Picture.At(WinRect.Min.X + One, Y);
					TestTrue(At + FString::Printf(TEXT(": %s: the left border's thin line on the line's row (%d,%d,%d)"), Shot.Name, Border.R, Border.G, Border.B), IsLine(Border));
					for (int32 X = WinRect.Min.X + One; X < WinRect.Max.X - One; ++X)
					{
						++Walked;
						const FColor C = Picture.At(X, Y);
						// A gap shows the ground (a dozen at most, more than 100 off); within 24 it is the line (the row's slots cast a faint
						// shadow on it, a few units at most).
						const int32 Dev = FMath::Max3(FMath::Abs(C.R - Border.R), FMath::Abs(C.G - Border.G), FMath::Abs(C.B - Border.B));
						MaxDev = FMath::Max(MaxDev, Dev);
						if (Dev > 24)
						{
							if (Gaps++ == 0)
							{
								FirstGap = FString::Printf(TEXT(" (first at %d,%d: %d,%d,%d)"), X - WinRect.Min.X, Y - WinRect.Min.Y, C.R, C.G, C.B);
							}
						}
					}
				}
				for (int32 Y = Line.Max.Y; Y < Line.Max.Y + One; ++Y)
				{
					for (int32 X = WinRect.Min.X + 2 * One; X < WinRect.Max.X - 2 * One; ++X)
					{
						DarkGaps += Picture.Luma(X, Y) > 12.f ? 1 : 0;
					}
				}
				TestEqual(At + FString::Printf(TEXT(": %s: the line from the left border's thin line to the right's: %d pixels, gaps%s"), Shot.Name, Walked, *FirstGap), Gaps, 0);
				TestEqual(At + FString::Printf(TEXT(": %s: the dark edge under the line, the inside's whole width"), Shot.Name), DarkGaps, 0);
				TestEqual(At + FString::Printf(TEXT(": %s: the line is the whole inside wide"), Shot.Name), Line.Width(), WinRect.Width() - 2 * F);
				TestEqual(At + FString::Printf(TEXT(": %s: the line 1 css px high"), Shot.Name), Line.Height(), One);
				Summary.Add(FString::Printf(TEXT("%s | %d | line walked: %d px, %d gaps, largest difference from the border's line %d; dark edge gaps %d"), Shot.Name, Step, Walked, Gaps, MaxDev, DarkGaps));
				// The marker on the third pack's place exactly while its window is open.
				TestEqual(At + TEXT(": ") + Shot.Name + TEXT(": the third pack's marker"), MarkerOf(W->GetRowPlace(2)) == TEXT("slot_selected"), Shot.bThirdOpen);
			}

			// The made-up items' slots, and the inside of the packs' places.
			TArray<FIntRect> MadeUp;
			for (int32 I = 0; I < (Shot.PackIndex == 0 ? 32 : S.Packs[Shot.PackIndex].Items.Num()); ++I)
			{
				MadeUp.Add(Local(RectOf(W->GetSlot(I))));
			}
			for (int32 R = 0; Shot.PackIndex == 0 && R < 7; ++R)
			{
				const FIntRect Place = Local(RectOf(W->GetRowPlace(R)));
				MadeUp.Add(FIntRect(Place.Min + FIntPoint(Css(4.f, Step), Css(4.f, Step)), Place.Max - FIntPoint(Css(4.f, Step), Css(4.f, Step))));
			}
			if (PersonalUIWholePicture::Compared(Step))
			{
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Base, MadeUp);
			}
			if (PersonalUIWholePicture::At(Step))
			{
				// Plan 48 fixes: no palette rectangles at this step.
				continue;
			}
			FPicture Reference;
			if (!bRef || !LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Shot.Name), Reference))
			{
				AddInfo(At + TEXT(": no reference for ") + Shot.Name);
				continue;
			}
			SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
			const TSharedPtr<FJsonObject>* RefObject = nullptr;
			if (!TestTrue(At + TEXT(": the json has ") + Shot.Name, (*StepObject)->TryGetObjectField(Shot.Name, RefObject)))
			{
				continue;
			}
			const TSharedPtr<FJsonObject>& Ref = *RefObject;
			// The pieces' places.
			TArray<TPair<FString, FIntRect>> Pieces;
			Pieces.Add({TEXT("window"), Local(Inside)});
			if (!Shot.bPinned)
			{
				Pieces.Add({TEXT("head"), Local(RectOf(W->GetHead()))});
				Pieces.Add({TEXT("name"), Local(RectOf(W->GetNameBox()))});
					Pieces.Add({TEXT("close"), Local(RectOf(W->GetCloseButton()))});
			}
			Pieces.Add({TEXT("grid"), Local(RectOf(W->GetGrid()))});
			Pieces.Add({TEXT("first_slot"), Local(RectOf(W->GetSlot(0)))});
			Pieces.Add({TEXT("second_slot"), Local(RectOf(W->GetSlot(1)))});
			Pieces.Add({TEXT("last_slot"), Local(RectOf(W->GetSlot(W->NumSlots() - 1)))});
			TArray<TPair<FString, FRefRect>> Wanted;
			for (const TPair<FString, FIntRect>& Piece : Pieces)
			{
				const TArray<FRefRect> R = RefRects(Ref, Piece.Key);
				Wanted.Add({Piece.Key, R.Num() == 1 ? R[0] : FRefRect{-999, -999, 0, 0}});
			}
			if (bMain)
			{
				Pieces.Add({TEXT("packs_row"), Local(RectOf(W->GetRow()))});
				Wanted.Add({TEXT("packs_row"), RefRects(Ref, TEXT("packs_row")).Num() == 1 ? RefRects(Ref, TEXT("packs_row"))[0] : FRefRect{-999, -999, 0, 0}});
				Pieces.Add({TEXT("line"), Local(FIntRect(WinRect.Min + W->GetLinePx().Min, WinRect.Min + W->GetLinePx().Max))});
				Wanted.Add({TEXT("line"), RefRects(Ref, TEXT("line")).Num() == 1 ? RefRects(Ref, TEXT("line"))[0] : FRefRect{-999, -999, 0, 0}});
				const TArray<TSharedPtr<FJsonValue>>* Places = nullptr;
				if (TestTrue(At + TEXT(": the json has pack_slots"), Ref->TryGetArrayField(TEXT("pack_slots"), Places) && Places->Num() == 8))
				{
					for (int32 R = 0; R < 8; ++R)
					{
						Pieces.Add({FString::Printf(TEXT("pack_slots %d"), R + 1), Local(RectOf(W->GetRowPlace(R)))});
						const TSharedPtr<FJsonValue>& V = (*Places)[R];
						FRefRect RR;
						if (V->Type == EJson::String)
						{
							RR = RectFromWords(V->AsString());
						}
						else if (V->AsArray().Num() == 4)
						{
							RR = {V->AsArray()[0]->AsNumber(), V->AsArray()[1]->AsNumber(), V->AsArray()[2]->AsNumber(), V->AsArray()[3]->AsNumber()};
						}
						Wanted.Add({FString::Printf(TEXT("pack_slots %d"), R + 1), RR});
					}
				}
			}
			TestEqual(At + TEXT(": ") + Shot.Name + TEXT(" columns"), 8, int32(Ref->GetNumberField(TEXT("columns"))));
			TestEqual(At + TEXT(": ") + Shot.Name + TEXT(" rows"), W->GetLayout().Y, int32(Ref->GetNumberField(TEXT("rows"))));
			double Worst = 0.0;
			FString WorstPiece;
			for (int32 I = 0; I < Pieces.Num(); ++I)
			{
				const FIntRect& C = Pieces[I].Value;
				const FRefRect& R = Wanted[I].Value;
				const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - R.X), FMath::Abs(C.Min.Y - R.Y)), FMath::Max(FMath::Abs(C.Width() - R.W), FMath::Abs(C.Height() - R.H)));
				if (Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Pieces[I].Key;
				}
				const FString Text = FString::Printf(TEXT("%s: %s %s within 2 px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, Shot.Name, *Pieces[I].Key,
					C.Min.X, C.Min.Y, C.Width(), C.Height(), R.X, R.Y, R.W, R.H);
				TestTrue(Text, Largest <= 2.0);
			}
			// Pixels, leaving out the item icons (examples in the reference: the main pack's first four rows, where the reference also
			// leaves three slots empty between its items; the side packs' items), the pack icons inside their places (the marker kept),
			// and the name (another font engine).
			TArray<FIntRect> Skip;
			auto SkipRect = [&](const FIntRect& R, int32 Grow) { Skip.Add(FIntRect(R.Min - FIntPoint(Grow, Grow), R.Max + FIntPoint(Grow, Grow))); };
			const int32 IconSlots = bMain ? 32 : S.Packs[Shot.PackIndex].Items.Num();
			for (int32 I = 0; I < IconSlots; ++I)
			{
				SkipRect(Local(RectOf(W->GetSlot(I))), 2);
			}
			if (bMain)
			{
				for (int32 R = 0; R < 7; ++R)
				{
					SkipRect(Local(RectOf(W->GetRowPlace(R))), -Css(4.f, Step));
				}
			}
			SkipRect(Local(RectOf(W->GetNameBox())), 2);
			double Sum = 0;
			int64 Count = 0, Over = 0;
			FPicture Diff = Client;
			for (int32 Y = 0; Y < FMath::Min(Client.H, Reference.H); ++Y)
			{
				for (int32 X = 0; X < FMath::Min(Client.W, Reference.W); ++X)
				{
					const FIntPoint P(X, Y);
					const bool bSkip = Skip.ContainsByPredicate([&P](const FIntRect& R) { return R.Contains(P); });
					const FColor A = Client.At(X, Y), B = Reference.At(X, Y);
					const int32 DR = FMath::Abs(A.R - B.R), DG = FMath::Abs(A.G - B.G), DB = FMath::Abs(A.B - B.B);
					const uint8 V = uint8(FMath::Min(255, FMath::Max3(DR, DG, DB) * 4));
					Diff.Pixels[Y * Diff.W + X] = bSkip ? FColor(0, 0, 60) : FColor(V, V, V);
					if (bSkip)
					{
						continue;
					}
					Sum += (DR + DG + DB) / 3.0;
					++Count;
					Over += FMath::Max3(DR, DG, DB) > 24 ? 1 : 0;
				}
			}
			SavePng(Base + TEXT("_diff.png"), Diff);
			const double Mean = Count ? Sum / Count : 0.0, Share = Count ? double(Over) / Count : 0.0;
			Summary.Add(FString::Printf(TEXT("%s | %d | %.2f (%s) | %.2f, %.2f%% | %dx%d, %dx%d"), Shot.Name, Step, Worst, *WorstPiece, Mean, Share * 100.0, Client.W, Client.H, Reference.W, Reference.H));
			AddInfo(Summary.Last());
			TestTrue(At + TEXT(": ") + Shot.Name + TEXT(": the client's size is the reference's"), Client.W == Reference.W && Client.H == Reference.H);
			TestTrue(FString::Printf(TEXT("%s: %s: pixels match the reference (mean %.2f, share > 24 %.2f%%)"), *At, Shot.Name, Mean, Share * 100.0), Mean <= 1.5 && Share <= 0.01);
		}
		PersonalUIPackWindows::HideAll();
		D.Options = FPersonalUIDeskOptions();
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}

// The ground does not move while a window is pinned (gvbz, 2026-11-30): the main window (the Backpack page's), a pack window, the main
// pack's window, rendered pinned and pinned with Quick-show held, at every step: every pixel of the ground behind the body is the same
// in both (the head, its buttons and the window's chrome around the body left out). The Shortcut Menu: ShortcutBars.PinnedStill.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowPinnedStillTest, "ACE.Personal.UI.PackWindow.PinnedStill",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowPinnedStillTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("PinnedStill.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	ON_SCOPE_EXIT
	{
		PersonalUIPackWindows::HideAll();
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
		PersonalUIScale::SetTestStep(0);
	};
	const FString Out = PictureDir() / TEXT("PinnedStill");
	TArray<FString> Summary;
	Summary.Add(TEXT("Window | step | body pixels compared | differing (> 1)"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	FPersonalUIBackpackSnapshot S = MakeInventory(3);
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1500.f, Step), Css(1000.f, Step));
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		PersonalUIBackpack::SetSnapshotForTests(&S);
		PersonalUIPackWindows::HideAll();
		PersonalUIMenu::CloseAll(TEXT("test"));
		D.Options = FPersonalUIDeskOptions();
		D.SetScreen(Screen, Step);
		struct FPiece
		{
			FString Name;
			FString Id;
			/** The body behind which the ground must not move (desktop pixels), and what is left out (the head and its buttons). */
			TFunction<FIntRect()> Body;
			TFunction<TArray<FIntRect>()> Skip;
			/**
			 * The main window: with Quick-show its frame picture is drawn over the whole window, and its inner shading (black, from 53 of
			 * 255 at the frame to none 36 css px in from the window's edge) darkens the edges of what lies under it. Those pixels are the
			 * frame's; the ground is compared outside that band, and only where it shows (the page's lines, text and icons left out).
			 */
			bool bFrameShade = false;
		};
		TArray<FPiece> Pieces;
		// The main window with the Backpack page.
		{
			const FString PageId = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
			D.MoveTo(PageId, FIntPoint(Css(20.f, Step), Css(20.f, Step)));
			Pieces.Add({TEXT("main window (Backpack page)"), PageId,
				[&D, PageId, Step]
				{
					// Pinned, the window shows from the line above its body: the body inside the frame, under the tab rows.
					const FIntRect P = D.PinnedRect(PageId), Whole = D.Rect(PageId);
					const int32 Fr = D.FramePx(PageId), O = D.PinnedLinePx();
					return FIntRect(Whole.Min.X + Fr, P.Min.Y + O, Whole.Max.X - Fr, Whole.Max.Y - Fr);
				},
				[] { return TArray<FIntRect>(); }, true});
		}
		// A side pack's window, 8 by 3.
		{
			const int32 Pack = S.Packs[1].Guid;
			FPersonalUIWindowSaved Saved;
			Saved.bHasSize = true;
			Saved.Steps = FIntPoint(8, 3);
			OpenPacks().SetPackWindowState(Pack, Saved);
			PersonalUIPackWindows::Open(Pack, EPersonalUIPressLook::Ready);
			const FString Id = PersonalUIPackWindows::IdFor(Pack);
			D.MoveTo(Id, FIntPoint(Css(950.f, Step), Css(20.f, Step)));
			Pieces.Add({TEXT("pack window"), Id, [&D, Id] { return D.Rect(Id); },
				[Pack, Step]
				{
					const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Pack);
					const FIntPoint Pad(Css(4.f, Step), Css(4.f, Step));
					return W ? TArray<FIntRect>{FIntRect(RectOf(W->GetHead()).Min - Pad, RectOf(W->GetHead()).Max + Pad)} : TArray<FIntRect>();
				}});
		}
		// The main pack's window.
		{
			PersonalUIPackWindows::Open(Player, EPersonalUIPressLook::Ready);
			const FString Id = PersonalUIPackWindows::IdFor(Player);
			D.MoveTo(Id, FIntPoint(Css(950.f, Step), Css(250.f, Step)));
			Pieces.Add({TEXT("main pack window"), Id, [&D, Id] { return D.Rect(Id); },
				[Step]
				{
					const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Player);
					const FIntPoint Pad(Css(4.f, Step), Css(4.f, Step));
					return W ? TArray<FIntRect>{FIntRect(RectOf(W->GetHead()).Min - Pad, RectOf(W->GetHead()).Max + Pad)} : TArray<FIntRect>();
				}});
		}
		for (const FPiece& Piece : Pieces)
		{
			PersonalUIWindows::SetPinned(Piece.Id, true);
		}
		D.Options.bQuickShow = false;
		Render(Root, Screen);
		const FPicture Pinned = Render(Root, Screen);
		TArray<FIntRect> Bodies;
		TArray<TArray<FIntRect>> Skips;
		TArray<FIntRect> Wholes;
		for (const FPiece& Piece : Pieces)
		{
			Bodies.Add(Piece.Body());
			Skips.Add(Piece.Skip());
			Wholes.Add(D.Rect(Piece.Id));
		}
		const int32 Shade = Css(36.f, Step);
		D.Options.bQuickShow = true;
		Render(Root, Screen);
		const FPicture Quick = Render(Root, Screen);
		D.Options.bQuickShow = false;
		for (int32 I = 0; I < Pieces.Num(); ++I)
		{
			const FIntRect& Body = Bodies[I];
			int64 Compared = 0, Differing = 0;
			FString First;
			FPicture Diff = Crop(Pinned, Body);
			for (int32 Y = Body.Min.Y; Y < Body.Max.Y; ++Y)
			{
				for (int32 X = Body.Min.X; X < Body.Max.X; ++X)
				{
					const FIntPoint P(X, Y);
					if (Skips[I].ContainsByPredicate([&P](const FIntRect& R) { return R.Contains(P); }))
					{
						Diff.Pixels[(Y - Body.Min.Y) * Diff.W + X - Body.Min.X] = FColor(0, 0, 60);
						continue;
					}
					if (Pieces[I].bFrameShade)
					{
						// Outside the frame picture's shading band, and the ground only: not a page piece or the pixel beside one.
						const FIntRect& Whole = Wholes[I];
						bool bPiece = X < Whole.Min.X + Shade || X >= Whole.Max.X - Shade || Y >= Whole.Max.Y - Shade;
						for (int32 DY = -1; DY <= 1 && !bPiece; ++DY)
						{
							for (int32 DX = -1; DX <= 1 && !bPiece; ++DX)
							{
								// Plan 48 fixes: or a piece's faint colored glow (the selected pack's blue one): the ground is grey.
								const FColor N = Pinned.At(X + DX, Y + DY);
								bPiece = Pinned.Luma(X + DX, Y + DY) > 40.f || FMath::Max3(N.R, N.G, N.B) - FMath::Min3(N.R, N.G, N.B) > 12;
							}
						}
						if (bPiece)
						{
							Diff.Pixels[(Y - Body.Min.Y) * Diff.W + X - Body.Min.X] = FColor(0, 0, 60);
							continue;
						}
					}
					const FColor A = Pinned.At(X, Y), B = Quick.At(X, Y);
					const int32 Most = FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B));
					Diff.Pixels[(Y - Body.Min.Y) * Diff.W + X - Body.Min.X] = FColor(uint8(FMath::Min(255, Most * 16)), 0, 0);
					++Compared;
					if (Most > 1 && Differing++ == 0)
					{
						First = FString::Printf(TEXT(" (first at %d,%d: %d,%d,%d pinned, %d,%d,%d with Quick-show)"), X - Body.Min.X, Y - Body.Min.Y, A.R, A.G, A.B, B.R, B.G, B.B);
					}
				}
			}
			const FString Name = Pieces[I].Name.Replace(TEXT(" "), TEXT("_")).Replace(TEXT("("), TEXT("")).Replace(TEXT(")"), TEXT(""));
			SavePng(Out / FString::Printf(TEXT("%d/%s_pinned.png"), Step, *Name), Crop(Pinned, Body));
			SavePng(Out / FString::Printf(TEXT("%d/%s_quickshow.png"), Step, *Name), Crop(Quick, Body));
			SavePng(Out / FString::Printf(TEXT("%d/%s_diff.png"), Step, *Name), Diff);
			Summary.Add(FString::Printf(TEXT("%s | %d | %lld | %lld"), *Pieces[I].Name, Step, Compared, Differing));
			TestTrue(At + FString::Printf(TEXT(": %s: the ground behind the body does not move with Quick-show (%lld pixels compared, %lld differ%s)"), *Pieces[I].Name, Compared, Differing, *First),
				Compared > 1000 && Differing == 0);
		}
		for (const FPiece& Piece : Pieces)
		{
			PersonalUIWindows::SetPinned(Piece.Id, false);
		}
		PersonalUIPackWindows::HideAll();
		PersonalUIMenu::CloseAll(TEXT("test"));
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}

// The pieces only in the world (gvbz, 2026-11-30; PersonalUIWorldGate.h): the layers that hold every own window and piece are shown in
// the world and hidden in every other state of the session (logging out to character selection, a quit, a lost connection, entering the
// world), and with the desktop interface hidden; read at every paint, so the frame that leaves the world shows none of them.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldGateTest, "ACE.Personal.UI.WorldGate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldGateTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	const EACESessionState States[] = {EACESessionState::Disconnected, EACESessionState::Connecting, EACESessionState::AwaitConnectRequest,
		EACESessionState::AwaitCharacterList, EACESessionState::CharacterSelect, EACESessionState::EnteringWorld, EACESessionState::InWorld, EACESessionState::Failed};
	for (const EACESessionState State : States)
	{
		const bool bWorld = State == EACESessionState::InWorld;
		const FString Name = StaticEnum<EACESessionState>()->GetNameStringByValue(int64(State));
		TestEqual(Name + TEXT(": the layers"), PersonalUIWorldGate::LayerVisibility(State, false) == EVisibility::SelfHitTestInvisible, bWorld);
		TestEqual(Name + TEXT(", desktop interface hidden: the layers hidden"), PersonalUIWorldGate::LayerVisibility(State, true), EVisibility::Collapsed);
	}
	// A layer with a piece on it, its state changed between two frames (as a logout or a quit: the frame of character selection).
	EACESessionState Now = EACESessionState::InWorld;
	bool bHidden = false;
	const TSharedRef<SConstraintCanvas> Layer = PersonalUIWorldGate::MakeLayer(TEXT("Test"), [&Now] { return Now; }, [&bHidden] { return bHidden; });
	Layer->AddSlot().Anchors(FAnchors(0.f, 0.f)).Offset(FMargin(10.f, 10.f, 40.f, 40.f))[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)];
	// The visibility as Slate reads it each frame (its attribute is updated in the prepass, before the paint).
	auto Vis = [&Layer] { Layer->SlatePrepass(1.f); return Layer->GetVisibility(); };
	TestEqual(TEXT("in the world: the layer shows"), Vis(), EVisibility::SelfHitTestInvisible);
	for (const EACESessionState Left : {EACESessionState::CharacterSelect, EACESessionState::Disconnected, EACESessionState::Failed})
	{
		Now = Left;
		TestEqual(StaticEnum<EACESessionState>()->GetNameStringByValue(int64(Left)) + TEXT(": the same layer hidden at once (read at the paint)"), Vis(), EVisibility::Collapsed);
	}
	Now = EACESessionState::InWorld;
	TestEqual(TEXT("in the world again: shown"), Vis(), EVisibility::SelfHitTestInvisible);
	bHidden = true;
	TestEqual(TEXT("the desktop interface hidden: hidden"), Vis(), EVisibility::Collapsed);
	bHidden = false;
	if (!GUsingNullRHI && FApp::CanEverRender())
	{
		static const FSlateColorBrush WhiteGround(FLinearColor::White);
		const FIntPoint Size(60, 60);
		const TSharedRef<SWidget> Root = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&WhiteGround).Padding(0.f)] + SOverlay::Slot()[Layer];
		Now = EACESessionState::InWorld;
		const FColor In = Render(Root, Size).At(25, 25);
		Now = EACESessionState::CharacterSelect;
		const FColor Out = Render(Root, Size).At(25, 25);
		TestTrue(FString::Printf(TEXT("rendered: the piece drawn in the world (%d,%d,%d)"), In.R, In.G, In.B), In.R < 100);
		TestTrue(FString::Printf(TEXT("rendered: none of it at character selection (%d,%d,%d)"), Out.R, Out.G, Out.B), Out.R > 200);
	}
	return true;
}

// After-merge build 4b (gvbz, 2026-12-02): Select All leaves protected items unselected; items picked by hand are not filtered.
// Hide UI fixes (2026-12-08): the menu of a protected item has no Select All row (before, it kept the item it was opened on selected).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackSelectAllProtectedTest, "ACE.Personal.UI.Backpack.SelectAllProtected",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackSelectAllProtectedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("SelectAllProtected.json"));
	FActionScene A;
	A.Scene->Paint();
	const int32 Gem = A.ItemAt(Player, 4);
	const TArray<int32> Gems = SameKind(Current(), Gem);
	if (!TestTrue(TEXT("several gems"), Gems.Num() > 3))
	{
		return false;
	}
	const int32 Other = Gems.Last() != Gem ? Gems.Last() : Gems[0];
	OpenPacks().SetItemProtected(Other, true);
	ON_SCOPE_EXIT
	{
		OpenPacks().SetItemProtected(Other, false);
		OpenPacks().SetItemProtected(Gem, false);
		A.Page->CloseTip();
	};
	ItemClicked(Gem, false, false);
	TestTrue(TEXT("a menu opens on a gem"), A.Page->OpenMenuFor(Gem, FVector2D(300, 300)));
	PickRow(EMenuRow::SelectAll);
	TestTrue(TEXT("Select All: every gem but the protected one"), Selection().Num() == Gems.Num() - 1 && !Selection().IsSelected(Other) && Selection().IsSelected(Gem));
	OpenPacks().SetItemProtected(Gem, true);
	ItemClicked(Gem, false, false);
	TestFalse(TEXT("the protected gem's menu: no Select All"), RightClicked(Gem).ContainsByPredicate([](const FMenuRowSpec& Row) { return Row.Row == EMenuRow::SelectAll; }));
	ItemClicked(Other, true, false);
	TestTrue(TEXT("Ctrl and click: a protected item is selected by hand"), Selection().IsSelected(Other) && Selection().IsSelected(Gem) && Selection().Num() == 2);
	return true;
}

// Hide UI prompt, step 5 (standards 5.2: Select All is automation): the items of a protected pack stay unselected too, and the rule is the
// same with Show Protected Items on and off.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackSelectAllProtectedPackTest, "ACE.Personal.UI.Backpack.SelectAllProtectedPack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackSelectAllProtectedPackTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("SelectAllProtectedPack.json"));
	FActionScene A;
	A.Scene->Paint();
	const int32 Gem = A.ItemAt(Player, 4);
	const TArray<int32> Gems = SameKind(Current(), Gem);
	// A gem in a side pack, and that pack.
	int32 SideGem = 0, SidePack = 0;
	for (const FPersonalUIBackpackPack& P : Current().Packs)
	{
		for (const FPersonalUIBackpackItem& It : P.Items)
		{
			if (!P.bMain && !SidePack && Gems.Contains(It.Guid))
			{
				SideGem = It.Guid;
				SidePack = P.Guid;
			}
		}
	}
	if (!TestTrue(TEXT("a gem in the main pack and one in a side pack"), Gems.Num() > 2 && SideGem != 0))
	{
		return false;
	}
	const int32 Other = Gems.Last() != Gem && Gems.Last() != SideGem ? Gems.Last() : Gems[1];
	const bool bShowWas = OpenPacks().IsShowProtected();
	OpenPacks().SetPackProtected(SidePack, true);
	OpenPacks().SetItemProtected(Other, true);
	ON_SCOPE_EXIT
	{
		OpenPacks().SetPackProtected(SidePack, false);
		OpenPacks().SetItemProtected(Other, false);
		OpenPacks().SetShowProtected(bShowWas);
		A.Page->CloseTip();
	};
	for (const bool bShow : {true, false})
	{
		OpenPacks().SetShowProtected(bShow);
		ItemClicked(Gem, false, false);
		TestTrue(TEXT("a menu opens on a gem"), A.Page->OpenMenuFor(Gem, FVector2D(300, 300)));
		PickRow(EMenuRow::SelectAll);
		const FString At = bShow ? TEXT("Show Protected Items on") : TEXT("Show Protected Items off");
		int32 InPack = 0;
		for (const int32 G : Gems)
		{
			const FPersonalUIBackpackPack* P = Current().FindPack(SidePack);
			InPack += P && P->Items.ContainsByPredicate([G](const FPersonalUIBackpackItem& It) { return It.Guid == G; }) ? 1 : 0;
		}
		TestFalse(FString::Printf(TEXT("%s: a gem of the protected pack is left unselected"), *At), Selection().IsSelected(SideGem));
		TestFalse(FString::Printf(TEXT("%s: a protected gem is left unselected"), *At), Selection().IsSelected(Other));
		TestEqual(FString::Printf(TEXT("%s: every other gem selected"), *At), Selection().Num(), Gems.Num() - InPack - 1);
		TestTrue(FString::Printf(TEXT("%s: the gem it was opened on"), *At), Selection().IsSelected(Gem));
	}
	return true;
}

// Hide UI fixes (2026-12-08; standards 5.2): the item menu of a protected item, or of an item in a protected pack, has no Select All row;
// the other rows are as built. With several selected there is no Select All (as built). By real right clicks on the Backpack page, a side
// pack's window and the main pack's window, with Show Protected Items on and off.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackSelectAllMenuProtectedTest, "ACE.Personal.UI.Backpack.SelectAllMenuProtected",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackSelectAllMenuProtectedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("SelectAllMenuProtected.json"));
	FActionScene A;
	A.Scene->Paint();
	// Three gems of one kind in the main pack (one to protect, two not) and one in a side pack.
	const int32 Gem = A.ItemAt(Player, 4);
	const TArray<int32> Gems = SameKind(Current(), Gem);
	TArray<int32> MainSlots;
	int32 SideGem = 0, SidePack = 0, SideSlot = INDEX_NONE;
	for (const FPersonalUIBackpackPack& P : Current().Packs)
	{
		for (int32 I = 0; I < P.Items.Num(); ++I)
		{
			if (!Gems.Contains(P.Items[I].Guid))
			{
				continue;
			}
			if (P.bMain)
			{
				MainSlots.Add(I);
			}
			else if (!SidePack)
			{
				SideGem = P.Items[I].Guid;
				SidePack = P.Guid;
				SideSlot = I;
			}
		}
	}
	if (!TestTrue(TEXT("three gems in the main pack and one in a side pack"), MainSlots.Num() >= 3 && SideGem != 0))
	{
		return false;
	}
	const int32 ProtSlot = MainSlots[0], FreeSlot = MainSlots[1];
	const int32 Prot = A.ItemAt(Player, ProtSlot), Free = A.ItemAt(Player, FreeSlot);
	const bool bShowWas = OpenPacks().IsShowProtected();
	OpenPacks().SetItemProtected(Prot, true);
	OpenPacks().SetPackProtected(SidePack, true);
	ON_SCOPE_EXIT
	{
		OpenPacks().SetItemProtected(Prot, false);
		OpenPacks().SetPackProtected(SidePack, false);
		OpenPacks().SetShowProtected(bShowWas);
		PersonalUIPackWindows::Close(SidePack, TEXT("test"));
		PersonalUIPackWindows::Close(Player, TEXT("test"));
		A.Page->CloseTip();
	};
	auto RowsOf = [](const TSharedPtr<SPersonalUIMenu>& Menu)
	{
		TArray<FString> Rows;
		if (Menu.IsValid())
		{
			for (const FPersonalUIMenuItem& It : Menu->GetItems())
			{
				Rows.Add(It.Text);
			}
		}
		return FString::Join(Rows, TEXT(", "));
	};
	auto CloseMenu = [&A] { PersonalUIControls::HandlePressAt(FVector2D(A.CenterOfSlot(Player, 70))); A.Scene->Paint(); };
	const FString Unprotected = TEXT("Examine, Select All, Move to Pack, Protect Items");
	const FString ProtectedItem = TEXT("Examine, Move to Pack, Unprotect Items");
	const FString InProtectedPack = TEXT("Examine, Move to Pack");
	for (const bool bShow : {true, false})
	{
		OpenPacks().SetShowProtected(bShow);
		const FString At = bShow ? TEXT("Show Protected Items on") : TEXT("Show Protected Items off");
		A.Scene->Paint();
		// The Backpack page, one selected (the right click selects it alone).
		EmptyClicked();
		A.Scene->Click(A.CenterOfSlot(Player, FreeSlot), EKeys::RightMouseButton);
		TestEqual(FString::Printf(TEXT("%s, page: an unprotected gem"), *At), RowsOf(A.Page->GetMenu()), Unprotected);
		CloseMenu();
		EmptyClicked();
		A.Scene->Click(A.CenterOfSlot(Player, ProtSlot), EKeys::RightMouseButton);
		TestEqual(FString::Printf(TEXT("%s, page: a protected gem (no Select All)"), *At), RowsOf(A.Page->GetMenu()), ProtectedItem);
		CloseMenu();
		// Several selected: no Select All, opened on a protected or an unprotected item.
		EmptyClicked();
		ItemClicked(Free, false, false);
		ItemClicked(Prot, true, false);
		A.Scene->Click(A.CenterOfSlot(Player, ProtSlot), EKeys::RightMouseButton);
		TestEqual(FString::Printf(TEXT("%s, page: two selected, opened on the protected one"), *At), RowsOf(A.Page->GetMenu()), FString(TEXT("Move to Pack, Protect Items, Unprotect Items")));
		TestEqual(FString::Printf(TEXT("%s, page: the selection kept"), *At), Selection().Num(), 2);
		CloseMenu();
		A.Scene->Click(A.CenterOfSlot(Player, FreeSlot), EKeys::RightMouseButton);
		TestEqual(FString::Printf(TEXT("%s, page: two selected, opened on the unprotected one"), *At), RowsOf(A.Page->GetMenu()), FString(TEXT("Move to Pack, Protect Items, Unprotect Items")));
		CloseMenu();
		// A side pack's window: an item in the protected pack.
		EmptyClicked();
		const TSharedPtr<SPersonalUIPackWindow> Side = OpenPackWindow(A, SidePack, FIntPoint(1050, 450));
		if (TestTrue(FString::Printf(TEXT("%s: the side pack's window"), *At), Side.IsValid()))
		{
			A.Scene->Click(CenterOfWindowSlot(A, Side, SideSlot), EKeys::RightMouseButton);
			TestEqual(FString::Printf(TEXT("%s, side pack's window: a gem in the protected pack (no Select All)"), *At), RowsOf(Side->GetHost()->GetMenu()), InProtectedPack);
			CloseMenu();
			EmptyClicked();
			ItemClicked(SideGem, false, false);
			ItemClicked(Free, true, false);
			A.Scene->Click(CenterOfWindowSlot(A, Side, SideSlot), EKeys::RightMouseButton);
			TestFalse(FString::Printf(TEXT("%s, side pack's window: two selected, no Select All"), *At), RowsOf(Side->GetHost()->GetMenu()).Contains(TEXT("Select All")));
			CloseMenu();
		}
		// The main pack's window: the protected gem and an unprotected one.
		EmptyClicked();
		const TSharedPtr<SPersonalUIPackWindow> Main = OpenPackWindow(A, Player, FIntPoint(1050, 700));
		if (TestTrue(FString::Printf(TEXT("%s: the main pack's window"), *At), Main.IsValid()))
		{
			A.Scene->Click(CenterOfWindowSlot(A, Main, ProtSlot), EKeys::RightMouseButton);
			TestEqual(FString::Printf(TEXT("%s, main pack's window: a protected gem (no Select All)"), *At), RowsOf(Main->GetHost()->GetMenu()), ProtectedItem);
			CloseMenu();
			EmptyClicked();
			A.Scene->Click(CenterOfWindowSlot(A, Main, FreeSlot), EKeys::RightMouseButton);
			TestEqual(FString::Printf(TEXT("%s, main pack's window: an unprotected gem"), *At), RowsOf(Main->GetHost()->GetMenu()), Unprotected);
			CloseMenu();
		}
		PersonalUIPackWindows::Close(SidePack, TEXT("test"));
		PersonalUIPackWindows::Close(Player, TEXT("test"));
		// Select All from the unprotected gem: as built, the protected gem and the protected pack's gem stay unselected.
		EmptyClicked();
		ItemClicked(Free, false, false);
		PickRow(EMenuRow::SelectAll);
		TestTrue(FString::Printf(TEXT("%s: Select All leaves the protected gem and the protected pack's gem"), *At), Selection().IsSelected(Free)
			&& !Selection().IsSelected(Prot) && !Selection().IsSelected(SideGem));
	}
	return true;
}

// Dragging on the model (2026-12-03): the model box takes the mouse. A worn item picked on the model acts through its equipment
// place's calls: a click selects it, Ctrl and Shift clicks do nothing, a double click uses it, a press and a move drag it (onto a
// pack slot it lands at that slot), a right click opens its menu. Where nothing is picked a click clears the selection; a right
// click, a double click or a drag there does nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIModelDragPressesTest, "ACE.Personal.UI.ModelDrag.Presses",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIModelDragPressesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("ModelDragPresses.json"));
	FActionScene A;
	const int32 PackGuid = Current().Packs[1].Guid;
	PersonalUIBackpack::SetPackOpen(PackGuid, true);
	A.Scene->Paint();
	const int32 Tunic = 0x80003001;
	// The figure: part 9 (the chest) under the point, or nothing; the chest's outermost worn item is the tunic.
	int32 PartUnder = 9;
	A.EnvCopy.ModelPartAt = [&PartUnder](FVector2D) { return PartUnder; };
	A.EnvCopy.UpperWorn = [](int64 Mask) { return (Mask & 0x202) != 0 ? 0x80003001 : 0; };
	PersonalUIBackpack::SetEnvForTests(&A.EnvCopy);
	A.Scene->Paint();
	const TSharedPtr<SPersonalUIBackpackModelBox> Box = A.Page->GetModelHit();
	if (!TestTrue(TEXT("the model box takes the mouse"), Box.IsValid() && TSharedPtr<SWidget>(Box) == A.Page->GetModelBox() && Box->GetVisibility() == EVisibility::Visible))
	{
		return false;
	}
	const FIntPoint Mid = A.CenterOf(A.Page->GetModelBox());
	TestEqual(TEXT("the point picks the tunic"), Box->ItemAt(FVector2D(Mid)), Tunic);
	auto WithKeys = [](FIntPoint P, FKey Button, bool bCtrl, bool bShift)
	{
		const FVector2D At = FVector2D(P) + FVector2D(0.5, 0.5);
		return FPointerEvent(0, At, At, TSet<FKey>({Button}), Button, 0.f, FModifierKeysState(bShift, false, bCtrl, false, false, false, false, false, false));
	};

	// A click: the tunic selected, the client's selected object, as on its place.
	ClearSelection(TEXT("test"));
	TestEqual(TEXT("a click: the press is the model box's"), A.Scene->Click(Mid), TSharedPtr<SWidget>(Box));
	TestEqual(TEXT("a click selects the worn item"), Selection().Get(), TArray<int32>({Tunic}));
	TestEqual(TEXT("a click: the client's selected object"), A.Server.Selected.Num() ? A.Server.Selected.Last() : 0, Tunic);
	TestEqual(TEXT("its place shows the selection outline"), A.Page->FindItemSlot(Tunic)->GetOutlineName(), FName(TEXT("slot_selected")));

	// Ctrl and Shift clicks do nothing, on the item or beside it.
	const FGeometry G = Box->GetPaintSpaceGeometry();
	const int32 Other = A.ItemAt(Player, 3);
	ItemClicked(Other, false, false);
	for (const bool bCtrl : {true, false})
	{
		for (const int32 Part : {9, int32(INDEX_NONE)})
		{
			PartUnder = Part;
			const FPointerEvent E = WithKeys(Mid, EKeys::LeftMouseButton, bCtrl, !bCtrl);
			Box->OnMouseButtonDown(G, E);
			Box->OnMouseButtonUp(G, E);
			TestEqual(FString::Printf(TEXT("%s click %s: the selection as it was"), bCtrl ? TEXT("a Ctrl") : TEXT("a Shift"), Part == 9 ? TEXT("on the tunic") : TEXT("beside the figure")),
				Selection().Get(), TArray<int32>({Other}));
		}
	}
	PartUnder = 9;

	// A double click uses the item.
	{
		const FPointerEvent E = FHitScene::Event(Mid, EKeys::LeftMouseButton);
		A.Server.Used.Reset();
		Box->OnMouseButtonDown(G, E);
		Box->OnMouseButtonUp(G, E);
		Box->OnMouseButtonDoubleClick(G, E);
		Box->OnMouseButtonUp(G, E);
		TestEqual(TEXT("a double click uses the worn item"), A.Server.Used, TArray<int32>({Tunic}));
		TestFalse(TEXT("a double click starts no drag"), IsDragging());
		PartUnder = INDEX_NONE;
		A.Server.Used.Reset();
		Box->OnMouseButtonDoubleClick(G, E);
		Box->OnMouseButtonUp(G, E);
		TestEqual(TEXT("a double click beside the figure does nothing"), A.Server.Used.Num(), 0);
		PartUnder = 9;
	}

	// A right click: the item's menu, the item selected first.
	ClearSelection(TEXT("test"));
	A.Scene->Click(Mid, EKeys::RightMouseButton);
	TestTrue(TEXT("a right click on the tunic opens its menu"), A.Page->GetMenu().IsValid());
	TestEqual(TEXT("the menu's item is selected"), Selection().Get(), TArray<int32>({Tunic}));
	A.Page->CloseTip();
	A.Scene->Paint();
	PartUnder = INDEX_NONE;
	A.Scene->Click(Mid, EKeys::RightMouseButton);
	TestFalse(TEXT("a right click beside the figure opens no menu"), A.Page->GetMenu().IsValid());

	// A click where nothing is picked clears the selection, as an empty slot; a drag there does nothing.
	ItemClicked(Other, false, false);
	A.Scene->Press(Mid);
	A.Scene->Move(Mid + FIntPoint(SPersonalUIItemSlot::DragThresholdPx() + 3, 0));
	TestFalse(TEXT("a drag beside the figure starts no drag"), IsDragging());
	A.Scene->Release(Mid + FIntPoint(SPersonalUIItemSlot::DragThresholdPx() + 3, 0));
	TestEqual(TEXT("and leaves the selection as it was"), Selection().Get(), TArray<int32>({Other}));
	A.Scene->Click(Mid);
	TestTrue(TEXT("a click beside the figure clears the selection"), Selection().IsEmpty());

	// A press and a move: under the slot's threshold nothing, past it the tunic's drag; onto a pack slot it lands at that slot.
	PartUnder = 9;
	A.Server.Sent.Reset();
	A.Scene->Press(Mid);
	A.Scene->Move(Mid + FIntPoint(SPersonalUIItemSlot::DragThresholdPx() - 1, 0));
	TestFalse(TEXT("a move under the threshold: no drag"), IsDragging());
	A.Scene->Move(Mid + FIntPoint(SPersonalUIItemSlot::DragThresholdPx() + 2, 0));
	TestTrue(TEXT("a move past the threshold: the drag starts"), IsDragging());
	TestEqual(TEXT("the drag carries the tunic"), DragLead(), Tunic);
	A.Scene->Release(Mid + FIntPoint(SPersonalUIItemSlot::DragThresholdPx() + 2, 0));
	const FIntPoint Onto = A.CenterOfSlot(PackGuid, 2);
	DragTo(FVector2D(Onto));
	A.Scene->Paint();
	TestEqual(TEXT("the pack slot under the pointer has the drop outline"), A.Page->GetBlockSlot(PackGuid, 2)->GetOutlineName(), FName(TEXT("slot_drop")));
	DropAt(FVector2D(Onto));
	A.Server.Run();
	TestEqual(TEXT("dropped on a pack slot: unequipped into that slot"), StepsOf(A.Server.Sent), MakeStep(EStepKind::Move, Tunic, PackGuid, 2).Describe());
	TestEqual(TEXT("the tunic is in the pack at that slot"), FindItem(Current(), Tunic).Pack, PackGuid);
	A.Page->CloseTip();
	return true;
}

// Dragging on the model (2026-12-03): the pointer resting on a worn part of the model shows that item's place tooltip. The pick for
// it runs only after the pointer moved on the model box, at most once a frame.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIModelDragTooltipTest, "ACE.Personal.UI.ModelDrag.Tooltip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIModelDragTooltipTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("ModelDragTooltip.json"));
	FActionScene A;
	const int32 Tunic = 0x80003001;
	int32 PartUnder = 9;
	int32 Asked = 0;
	A.EnvCopy.ModelPartAt = [&PartUnder, &Asked](FVector2D) { ++Asked; return PartUnder; };
	A.EnvCopy.UpperWorn = [](int64 Mask) { return (Mask & 0x202) != 0 ? 0x80003001 : 0; };
	PersonalUIBackpack::SetEnvForTests(&A.EnvCopy);
	A.Scene->Paint();
	const TSharedPtr<SPersonalUIBackpackModelBox> Box = A.Page->GetModelHit();
	const FIntPoint Mid = A.CenterOf(A.Page->GetModelBox());
	const FGeometry G = Box->GetPaintSpaceGeometry();
	const FString PlaceTip = A.Page->TipFor(A.Page->FindItemSlot(Tunic));
	TestFalse(TEXT("the tunic's place has a tooltip"), PlaceTip.IsEmpty());
	TestTrue(TEXT("before the pointer is on the model: no tooltip, no pick"), A.Page->ModelTipText().IsEmpty() && Asked == 0);
	auto MoveTo = [&](FIntPoint P)
	{
		const FVector2D At = FVector2D(P) + FVector2D(0.5, 0.5);
		Box->OnMouseMove(G, FPointerEvent(0, At, At, TSet<FKey>(), FKey(), 0.f, FModifierKeysState()));
	};
	MoveTo(Mid);
	MoveTo(Mid + FIntPoint(1, 0));
	MoveTo(Mid + FIntPoint(2, 0));
	TestEqual(TEXT("over the tunic: its place's tooltip"), A.Page->ModelTipText(), PlaceTip);
	TestEqual(TEXT("three moves in one frame: one pick"), Asked, 1);
	A.Page->ModelTipText();
	TestEqual(TEXT("asked again in the same frame: no pick"), Asked, 1);
	++GFrameCounter;
	TestEqual(TEXT("the next frame with no move: the same tooltip"), A.Page->ModelTipText(), PlaceTip);
	TestEqual(TEXT("and no pick"), Asked, 1);
	PartUnder = INDEX_NONE;
	MoveTo(Mid + FIntPoint(3, 0));
	++GFrameCounter;
	TestTrue(TEXT("moved onto bare skin or beside the figure: no tooltip"), A.Page->ModelTipText().IsEmpty());
	TestEqual(TEXT("one more pick"), Asked, 2);
	PartUnder = 9;
	MoveTo(Mid);
	Box->OnMouseLeave(FPointerEvent());
	++GFrameCounter;
	TestTrue(TEXT("the pointer off the model: no tooltip"), A.Page->ModelTipText().IsEmpty());
	TestEqual(TEXT("and no pick"), Asked, 2);
	return true;
}

// Dragging on the model (2026-12-03): a drop on the model through the page: a wearable item worn, a mana stone used on the character
// (no notice), an item that cannot be worn shows the notice; on an equipment place no notice.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIModelDragDropsTest, "ACE.Personal.UI.ModelDrag.Drops",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIModelDragDropsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	FFixture Fixture(TEXT("ModelDragDrops.json"));
	FActionScene A;
	const int32 Stone = A.ItemAt(Player, 3);
	const int32 Gem = A.ItemAt(Player, 4);
	const int32 Helm = A.ItemAt(Player, 10);
	TestEqual(TEXT("the made-up helm in the main backpack's 11th slot"), Helm, 0x8000100A);
	TArray<int32> UsedOnSelf;
	TArray<FString> Notices;
	A.EnvCopy.Facts.UsedOnTarget = [Stone](int32 Guid) { return Guid == Stone; };
	A.EnvCopy.UseOnCharacter = [&UsedOnSelf](int32 Guid) { UsedOnSelf.Add(Guid); };
	A.EnvCopy.Notice = [&Notices](const FString& Text) { Notices.Add(Text); };
	PersonalUIBackpack::SetEnvForTests(&A.EnvCopy);
	A.Scene->Paint();
	const FIntPoint Model = A.CenterOf(A.Page->GetModelBox());
	TestEqual(TEXT("the model is a drop target"), PersonalUIBackpack::TargetAt(FVector2D(Model)).Kind, EDropKind::Equip);

	// Fixes A: held over the model, an item the drop would use on the character has the model as its drop target, as an item that
	// would be equipped; an item the model cannot take has none.
	auto HeldOverModel = [&](int32 Guid, int32 Slot)
	{
		PersonalUIBackpack::BeginDrag(Guid, FVector2D(A.CenterOfSlot(Player, Slot)));
		PersonalUIBackpack::DragTo(FVector2D(Model));
		const FDropTarget Target = PersonalUIBackpack::DragTarget();
		PersonalUIBackpack::CancelDrag();
		A.Scene->Paint();
		return Target;
	};
	const FDropTarget HelmTarget = HeldOverModel(Helm, 10);
	TestTrue(TEXT("a helm held over the model: the model is its drop target"), HelmTarget.Kind == EDropKind::Equip && HelmTarget.Place == INDEX_NONE);
	TestTrue(TEXT("a mana stone held over the model: the same drop target"), HeldOverModel(Stone, 3) == HelmTarget);
	TestTrue(TEXT("an item the model cannot take, held over it: no drop target"), HeldOverModel(Gem, 4).Kind == EDropKind::None);
	TestEqual(TEXT("holding uses and sends nothing"), UsedOnSelf.Num() + Notices.Num() + A.Server.Sent.Num(), 0);

	A.Drag(Stone, A.CenterOfSlot(Player, 3), Model);
	TestEqual(TEXT("a mana stone on the model: used on the character"), UsedOnSelf, TArray<int32>({Stone}));
	TestEqual(TEXT("and no notice"), Notices.Num(), 0);
	TestEqual(TEXT("and nothing sent by the queue"), A.Server.Sent.Num(), 0);

	A.Drag(Gem, A.CenterOfSlot(Player, 4), Model);
	TestEqual(TEXT("an item that cannot be worn on the model: the notice"), Notices, TArray<FString>({TEXT("That item cannot be equipped there.")}));
	TestEqual(TEXT("and nothing used or sent"), UsedOnSelf.Num() + A.Server.Sent.Num(), 1);

	Notices.Reset();
	const int32 HeadPlace = PersonalUIBackpack::FindPlace(TEXT("Head"));
	A.Drag(Gem, A.CenterOfSlot(Player, 4), A.CenterOf(A.Page->GetPlace(HeadPlace)));
	TestEqual(TEXT("on an equipment place: no notice"), Notices.Num(), 0);
	A.Drag(Stone, A.CenterOfSlot(Player, 3), A.CenterOf(A.Page->GetPlace(HeadPlace)));
	TestEqual(TEXT("a mana stone on an equipment place: not used"), UsedOnSelf.Num(), 1);

	A.Drag(Helm, A.CenterOfSlot(Player, 10), Model);
	A.Server.Run();
	TestEqual(TEXT("a helm on the model: worn"), StepsOf(A.Server.Sent), MakeStep(EStepKind::Wield, Helm, 0, 0, ACEEquipMask::HeadWear).Describe());
	TestEqual(TEXT("and no notice"), Notices.Num(), 0);
	return true;
}

// Fix round B (2026-12-03), a use on a target: while a use is pending, the press, the click, the double click, the drag and the right
// click of an own item ask the one check first. The press selects nothing and the release is the target; a press that moves stays that
// click; the fast second press uses nothing; a target that does not fit keeps the use pending; a right click cancels it and gives the
// menu; on the model the worn item under the pointer, else the character; the cursor is shown for the item the pointer is on.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackUseTargetTest, "ACE.Personal.UI.Backpack.UseTarget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackUseTargetTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("UseTarget.json"));
	FActionScene A;
	const int32 Stone = A.ItemAt(Player, 3), Gem = A.ItemAt(Player, 4), Helm = A.ItemAt(Player, 10);
	const int32 Tunic = 0x80003001;
	// A made-up pending use, as the bridge answers (FPersonalNewInterface::TakeUseTarget): the calls it would make, in order.
	bool bPending = false;
	int32 NoFit = 0;
	TArray<FString> Calls, Cursors;
	A.EnvCopy.PendingUse = [&](int32 Guid, EUseAsk Ask)
	{
		if (!bPending)
		{
			return false;
		}
		switch (Ask)
		{
		case EUseAsk::Complete:
			Calls.Add(FString::Printf(TEXT("target %08X"), uint32(Guid)));
			// As his call: a target that does not fit keeps the use pending.
			bPending = Guid == NoFit;
			break;
		case EUseAsk::CompleteOnCharacter:
			Calls.Add(TEXT("target character"));
			bPending = false;
			break;
		case EUseAsk::Cancel:
			Calls.Add(TEXT("cancel"));
			bPending = false;
			break;
		default:
			break;
		}
		return true;
	};
	A.EnvCopy.UseCursor = [&Cursors](int32 Guid, bool bCharacter) { Cursors.Add(bCharacter ? FString(TEXT("character")) : FString::Printf(TEXT("%08X"), uint32(Guid))); };
	int32 PartUnder = 9;
	A.EnvCopy.ModelPartAt = [&PartUnder](FVector2D) { return PartUnder; };
	A.EnvCopy.UpperWorn = [](int64 Mask) { return (Mask & 0x202) != 0 ? 0x80003001 : 0; };
	SetEnvForTests(&A.EnvCopy);
	A.Scene->Paint();
	const FIntPoint OnGem = A.CenterOfSlot(Player, 4), OnHelm = A.CenterOfSlot(Player, 10);
	auto Target = [](int32 Guid) { return FString::Printf(TEXT("target %08X"), uint32(Guid)); };

	// No use pending: everything as before, and the check does nothing.
	TestFalse(TEXT("no use pending"), IsUsePending());
	A.Scene->Click(OnGem);
	TestEqual(TEXT("no use pending: a click selects"), Selection().Get(), TArray<int32>({Gem}));
	TestEqual(TEXT("and nothing is a target"), Calls.Num(), 0);
	ClearSelection(TEXT("test"));
	const int32 SelectedBefore = A.Server.Selected.Num();

	// The press (ItemPressed) selects nothing; a move past the drag threshold starts no drag (BeginDrag); the release (ItemClicked) is the target.
	bPending = true;
	TestTrue(TEXT("a use is pending"), IsUsePending());
	const TSharedPtr<SWidget> Took = A.Scene->Press(OnGem);
	TestTrue(TEXT("the slot takes the press"), Took.IsValid() && Took == TSharedPtr<SWidget>(A.Page->GetBlockSlot(Player, 4)));
	TestTrue(TEXT("pending: the press selects nothing"), Selection().IsEmpty() && A.Server.Selected.Num() == SelectedBefore);
	TestEqual(TEXT("and is not yet the target"), Calls.Num(), 0);
	A.Scene->Move(OnGem + FIntPoint(9, 3));
	TestFalse(TEXT("pending: a press that moves starts no drag"), IsDragging());
	TestTrue(TEXT("the slot keeps the press"), A.Page->GetBlockSlot(Player, 4)->GetPress().IsHeld() && !A.Page->GetBlockSlot(Player, 4)->IsDragging());
	A.Scene->Release(OnGem + FIntPoint(9, 3));
	TestEqual(TEXT("pending: the release is the target, through the one check"), Calls, TArray<FString>({Target(Gem)}));
	TestTrue(TEXT("and nothing is selected"), Selection().IsEmpty() && A.Server.Selected.Num() == SelectedBefore);
	TestFalse(TEXT("the use went out"), bPending);

	// The click that completed the use arms no double click: the fast second press (it arrives as a double click) uses nothing.
	A.Scene->Paint();
	const TSharedPtr<SPersonalUIItemSlot> GemSlot = A.Page->GetBlockSlot(Player, 4);
	GemSlot->OnMouseButtonDoubleClick(GemSlot->GetPaintSpaceGeometry(), FHitScene::Event(OnGem, EKeys::LeftMouseButton));
	TestEqual(TEXT("the fast second press after the completing click uses nothing"), A.Server.Used.Num(), 0);
	TestEqual(TEXT("and is no target"), Calls.Num(), 1);
	// A full click later and its second press: a double click as before.
	A.Scene->Click(OnGem);
	A.Scene->Paint();
	A.Page->GetBlockSlot(Player, 4)->OnMouseButtonDoubleClick(A.Page->GetBlockSlot(Player, 4)->GetPaintSpaceGeometry(), FHitScene::Event(OnGem, EKeys::LeftMouseButton));
	TestEqual(TEXT("afterwards a double click uses the item as before"), A.Server.Used, TArray<int32>({Gem}));
	ClearSelection(TEXT("test"));

	// A target that does not fit keeps the use pending (his message is his call's); the second press still uses nothing; the next click is the target.
	Calls.Reset();
	bPending = true;
	NoFit = Gem;
	A.Scene->Click(OnGem);
	TestTrue(TEXT("a target that does not fit: asked, the use stays pending, nothing selected"), Calls == TArray<FString>({Target(Gem)}) && bPending && Selection().IsEmpty());
	ItemDoubleClicked(Gem);
	TestTrue(TEXT("its fast second press: nothing used, nothing asked"), A.Server.Used.Num() == 1 && Calls.Num() == 1);
	A.Scene->Click(OnHelm);
	TestTrue(TEXT("the next click on a fitting item is the target"), Calls == TArray<FString>({Target(Gem), Target(Helm)}) && !bPending && Selection().IsEmpty());
	NoFit = 0;

	// ItemDoubleClicked with a use pending and no click before it: the target, never a use.
	Calls.Reset();
	bPending = true;
	ItemPressed(Stone, false, false);
	ItemDoubleClicked(Helm);
	TestTrue(TEXT("a second press that comes as a double click while a use is pending: the target, nothing used"), Calls == TArray<FString>({Target(Helm)}) && A.Server.Used.Num() == 1);

	// BeginDrag.
	bPending = true;
	TestFalse(TEXT("pending: BeginDrag starts nothing"), BeginDrag(Gem, FVector2D(OnGem)));
	TestTrue(TEXT("no drag, nothing selected"), !IsDragging() && Selection().IsEmpty());
	bPending = false;
	TestTrue(TEXT("no use pending: BeginDrag as before"), BeginDrag(Gem, FVector2D(OnGem)) && IsDragging());
	CancelDrag();
	ClearSelection(TEXT("test"));

	// RightClicked: cancels the use, then the menu as always (the item selected, its rows).
	Calls.Reset();
	bPending = true;
	const TArray<FMenuRowSpec> Rows = RightClicked(Helm);
	TestEqual(TEXT("pending: a right click cancels the use"), Calls, TArray<FString>({TEXT("cancel")}));
	TestTrue(TEXT("and then does what a right click does: the item selected, its menu's rows"), Rows.Num() > 0 && Selection().Get() == TArray<int32>({Helm}) && !bPending);
	ClearSelection(TEXT("test"));
	A.Scene->Paint();

	// The model: the worn item under the pointer; where nothing is picked, the character. A press that moves stays the click.
	const TSharedPtr<SPersonalUIBackpackModelBox> Box = A.Page->GetModelHit();
	if (!TestTrue(TEXT("the model box"), Box.IsValid()))
	{
		return false;
	}
	const FIntPoint Mid = A.CenterOf(A.Page->GetModelBox());
	Calls.Reset();
	bPending = true;
	PartUnder = 9;
	A.Scene->Press(Mid);
	TestTrue(TEXT("the model, pending: the press selects nothing"), Selection().IsEmpty() && Calls.Num() == 0);
	A.Scene->Move(Mid + FIntPoint(10, 0));
	TestFalse(TEXT("the model, pending: a press that moves starts no drag"), IsDragging());
	A.Scene->Release(Mid + FIntPoint(10, 0));
	TestTrue(TEXT("the model, pending: the worn item under the pointer is the target"), Calls == TArray<FString>({Target(Tunic)}) && Selection().IsEmpty());
	Calls.Reset();
	bPending = true;
	PartUnder = INDEX_NONE;
	A.Scene->Click(Mid);
	TestEqual(TEXT("the model, pending, nothing picked: the character is the target"), Calls, TArray<FString>({TEXT("target character")}));
	A.Scene->Click(OnGem);
	Calls.Reset();
	A.Scene->Click(Mid);
	TestTrue(TEXT("the model, no use pending, nothing picked: clears the selection as before"), Selection().IsEmpty() && Calls.Num() == 0);

	// The cursor: for the item of the slot the pointer is on, each frame while a use is pending; none without one or off the slot.
	A.Scene->Paint();
	const TSharedPtr<SPersonalUIItemSlot> HelmSlot = A.Page->GetBlockSlot(Player, 10);
	const FPointerEvent NoButton = FHitScene::Event(OnHelm, FKey());
	HelmSlot->OnMouseEnter(HelmSlot->GetPaintSpaceGeometry(), NoButton);
	TickActions();
	TestEqual(TEXT("no use pending: no cursor asked for"), Cursors.Num(), 0);
	bPending = true;
	TickActions();
	TickActions();
	TestEqual(TEXT("pending, the pointer on a slot: the cursor for its item, each frame"), Cursors, TArray<FString>({FString::Printf(TEXT("%08X"), uint32(Helm)), FString::Printf(TEXT("%08X"), uint32(Helm))}));
	TestTrue(TEXT("the hover shows no selection frame"), Selection().IsEmpty() && HelmSlot->GetOutlineName().IsNone());
	HelmSlot->OnMouseLeave(NoButton);
	Cursors.Reset();
	TickActions();
	TestEqual(TEXT("the pointer off the slot: no cursor asked for"), Cursors.Num(), 0);
	// Over the model: the worn item under the pointer, else the character (the pointer comes onto it anew: it left it for the slots).
	PartUnder = 9;
	Box->OnMouseLeave(FHitScene::Event(OnHelm, FKey()));
	Box->OnMouseMove(Box->GetPaintSpaceGeometry(), FHitScene::Event(Mid, FKey()));
	++GFrameCounter;
	TickActions();
	TestEqual(TEXT("pending, over a worn item on the model: the cursor for it"), Cursors, TArray<FString>({FString::Printf(TEXT("%08X"), uint32(Tunic))}));
	PartUnder = INDEX_NONE;
	Box->OnMouseMove(Box->GetPaintSpaceGeometry(), FHitScene::Event(Mid + FIntPoint(4, 0), FKey()));
	++GFrameCounter;
	Cursors.Reset();
	TickActions();
	TestEqual(TEXT("pending, over the model where nothing is picked: the cursor for the character"), Cursors, TArray<FString>({TEXT("character")}));
	Box->OnMouseLeave(FHitScene::Event(Mid, FKey()));
	bPending = false;
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Inventory sort (2026-12-05): the Sort gem of a pack heading, its menu of the three sort types, and the sort as a series.
#include "Personal/UI/PersonalUIBackpackSort.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Algo/Reverse.h"
#include "Widgets/SBoxPanel.h"

namespace PersonalUIBackpackTests
{
	TArray<int32> PackOrder(int32 Pack)
	{
		TArray<int32> Out;
		if (const FPersonalUIBackpackPack* P = Current().FindPack(Pack))
		{
			for (const FPersonalUIBackpackItem& It : P->Items)
			{
				Out.Add(It.Guid);
			}
		}
		return Out;
	}

	/** The developer's own saved sort type is put back when a test ends. */
	struct FSortTypeKeeper
	{
		PersonalUISort::EType Before;
		FSortTypeKeeper()
			: Before(SortType())
		{
			SetSortType(PersonalUISort::EType::ItemType);
		}
		~FSortTypeKeeper()
		{
			SetSortType(Before);
		}
	};

	FPicture Enlarge(const FPicture& P, int32 Times)
	{
		FPicture Out;
		Out.W = P.W * Times;
		Out.H = P.H * Times;
		Out.Pixels.SetNumUninitialized(Out.W * Out.H);
		for (int32 Y = 0; Y < Out.H; ++Y)
		{
			for (int32 X = 0; X < Out.W; ++X)
			{
				Out.Pixels[Y * Out.W + X] = P.At(X / Times, Y / Times);
			}
		}
		return Out;
	}
}

// The gem's three states (available, a protected pack, a running series), fewer than two items, the tooltip for each type, the
// menu's rows and the filled radio, a row click changing the type and not sorting, the type kept across a restart, and a right click
// on Pack Window doing what it did. Automation build 1 (2026-12-05): two gems, Sort and Pack Window, in the last two of the old places.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackSortGemTest, "ACE.Personal.UI.Backpack.SortGem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackSortGemTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using PersonalUISort::EType;
	FFixture Fixture(TEXT("SortGem.json"));
	FSortTypeKeeper Keeper;
	FActionScene A;
	auto Heading = [&](int32 Pack) { A.Scene->Paint(); return A.Page->GetBlockHeading(Pack); };
	auto SortGem = [&](int32 Pack) { return Heading(Pack)->GetGems()[0]; };

	// Two gems: Sort, Pack Window. Sort is the built small gem with the Sort by Item Type symbol, a one-action gem.
	{
		const TSharedPtr<SPersonalUIHeading> H = Heading(Player);
		if (!TestTrue(TEXT("two gems on a pack heading"), H.IsValid() && H->GetGems().Num() == 2))
		{
			return false;
		}
		TestEqual(TEXT("the names of the block's gems"), FString::Join(SPersonalUIBackpackPage::BlockGemNames(), TEXT(", ")), FString(TEXT("Sort, Pack Window")));
		TestEqual(TEXT("the first is Sort"), A.Page->TipFor(H->GetGems()[0]), FString(TEXT("Sort by: Item Type")));
		TestEqual(TEXT("the second is Pack Window"), A.Page->TipFor(H->GetGems()[1]), FString(TEXT("Pack Window")));
		TestTrue(TEXT("Sort is a small gem with the built symbol"), H->GetGems()[0]->IsSmall() && H->GetGems()[0]->GetSymbolName() == FName(TEXT("sym_sort_by_item_type_sm_off")));
		TestTrue(TEXT("only Sort takes a right click"), H->GetGemRightClicks().Num() == 2 && H->GetGemRightClicks()[0].IsValid() && !H->GetGemRightClicks()[1].IsValid());
		// The last two of the old places: Pack Window where it was (the tail of 110 after it), Sort one pitch before it, where
		// Protect Pack was; the line runs under both and to the heading's end.
		const FIntRect HR = RectOf(H), R0 = RectOf(H->GetGems()[0]), R1 = RectOf(H->GetGems()[1]);
		const int32 Gem = PersonalUIScale::Px(ESize::GemSmall), Pitch = Gem + PersonalUISizes::CssPx(10.f, 100);
		TestEqual(TEXT("Pack Window ends where the tail starts"), HR.Max.X - R1.Max.X, PersonalUISizes::CssPx(110.f, 100));
		TestTrue(TEXT("Sort one pitch before it, on the same row"), R1.Min.X - R0.Min.X == Pitch && R0.Min.Y == R1.Min.Y);
	}

	// Available: a pack that is not protected, no series, two or more items that may move.
	TestTrue(TEXT("available on the main pack"), SortGem(Player)->IsEnabled() && CanSortPack(Player));
	TestFalse(TEXT("available: not the not-available body"), SortGem(Player)->GetBodyName().ToString().EndsWith(TEXT("disabled")));
	{
		const int32 Before = SortCountUpdatesForTests();
		for (int32 I = 0; I < 50; ++I)
		{
			CanSortPack(Player);
			A.Scene->Paint();
		}
		TestEqual(TEXT("the items that may move are not counted again while nothing changes"), SortCountUpdatesForTests(), Before);
	}

	// A protected pack: drawn not available, a click does nothing, a right click still opens the menu.
	SetPackProtected(Player, true);
	TestFalse(TEXT("a protected pack: not available"), SortGem(Player)->IsEnabled());
	TestTrue(TEXT("a protected pack: the not-available body"), SortGem(Player)->GetBodyName().ToString().EndsWith(TEXT("disabled")));
	A.Scene->Click(A.CenterOf(SortGem(Player)));
	TestTrue(TEXT("a protected pack: a click does nothing"), !IsBusy() && A.Server.Sent.Num() == 0);
	TestFalse(TEXT("a protected pack: the sort starts nothing"), SortPack(Player));
	Heading(Player)->GetGemRightClicks()[0]->RightClickForTests();
	TestTrue(TEXT("a protected pack: a right click still opens the menu"), A.Page->GetMenu().IsValid());
	A.Page->CloseTip();
	SetPackProtected(Player, false);
	TestTrue(TEXT("unprotected: available again"), SortGem(Player)->IsEnabled());

	// The right click as the mouse sends it: the press is taken before the gem, the release over the gem opens the menu.
	{
		const TSharedPtr<SPersonalUIGemRightClick> Click = Heading(Player)->GetGemRightClicks()[0];
		const FIntPoint P = A.CenterOf(Click);
		const FGeometry G = Click->GetPaintSpaceGeometry();
		TestFalse(TEXT("the left press goes on to the gem"), Click->OnPreviewMouseButtonDown(G, FHitScene::Event(P, EKeys::LeftMouseButton)).IsEventHandled());
		TestTrue(TEXT("the right press is taken"), Click->OnPreviewMouseButtonDown(G, FHitScene::Event(P, EKeys::RightMouseButton)).IsEventHandled());
		TestFalse(TEXT("no menu on the press"), A.Page->GetMenu().IsValid());
		Click->OnMouseButtonUp(G, FHitScene::Event(P, EKeys::RightMouseButton));
		TestTrue(TEXT("the menu on the release over the gem"), A.Page->GetMenu().IsValid());
		A.Page->CloseTip();
		Click->OnPreviewMouseButtonDown(G, FHitScene::Event(P, EKeys::RightMouseButton));
		Click->OnMouseButtonUp(G, FHitScene::Event(P + FIntPoint(200, 0), EKeys::RightMouseButton));
		TestFalse(TEXT("no menu on a release elsewhere"), A.Page->GetMenu().IsValid());
	}

	// The menu: three rows with a radio, the chosen type's filled; a row chooses its type, closes the menu and sorts nothing.
	auto OpenMenu = [&]() -> TSharedPtr<SPersonalUIMenu>
	{
		Heading(Player)->GetGemRightClicks()[0]->RightClickForTests();
		A.Scene->Paint();
		return A.Page->GetMenu();
	};
	auto Filled = [](const TSharedPtr<SPersonalUIMenu>& Menu)
	{
		FString Out;
		for (const FPersonalUIMenuItem& Row : Menu->GetItems())
		{
			Out += Row.bChecked ? TEXT("1") : TEXT("0");
		}
		return Out;
	};
	{
		const TSharedPtr<SPersonalUIMenu> Menu = OpenMenu();
		if (!TestTrue(TEXT("the menu opens with three rows"), Menu.IsValid() && Menu->GetItems().Num() == 3))
		{
			return false;
		}
		TestTrue(TEXT("the rows: Item Type, Weight, Value"), Menu->GetItems()[0].Text == TEXT("Item Type") && Menu->GetItems()[1].Text == TEXT("Weight") && Menu->GetItems()[2].Text == TEXT("Value"));
		TestTrue(TEXT("every row has a radio"), Menu->HasRadioRows() && !Menu->GetItems().ContainsByPredicate([](const FPersonalUIMenuItem& Row) { return !Row.bRadio || !Row.bEnabled; }));
		TestEqual(TEXT("Item Type's radio is filled"), Filled(Menu), FString(TEXT("100")));
		// The mock-up is 132 wide; the longest row (the radio's 31, Item Type, the menus' 28 at the right) needs one pixel more.
		TestTrue(FString::Printf(TEXT("the menu is as wide as the mock-up within a pixel at 100%% (132; it is %d)"), Menu->SizePx().X), FMath::Abs(Menu->SizePx().X - 132) <= 1);
		TestEqual(TEXT("three rows of 28 inside the 2 px frame"), Menu->SizePx().Y, 3 * 28 + 4);
		TestEqual(TEXT("a row's text starts after the radio: 6, 18, 7"), PersonalUIMenuCheck::TextLeftCss(Menu->GetItems()), 31.f);
		const TArray<int32> Before = PackOrder(Player);
		Menu->Pick(1);
		A.Scene->Paint();
		TestTrue(TEXT("a row click chooses the type"), SortType() == EType::Weight);
		TestFalse(TEXT("and closes the menu"), A.Page->GetMenu().IsValid());
		TestTrue(TEXT("and does not sort"), !IsBusy() && A.Server.Sent.Num() == 0 && PackOrder(Player) == Before);
		TestEqual(TEXT("the tooltip names the type: Weight"), A.Page->TipFor(SortGem(Player)), FString(TEXT("Sort by: Weight")));
		TestEqual(TEXT("the tooltip on another pack's heading too (one choice for every pack)"), SortTip(), FString(TEXT("Sort by: Weight")));
	}
	{
		const TSharedPtr<SPersonalUIMenu> Menu = OpenMenu();
		if (TestTrue(TEXT("the menu opens again"), Menu.IsValid()))
		{
			TestEqual(TEXT("Weight's radio is filled"), Filled(Menu), FString(TEXT("010")));
			// Kept across a restart of the interface: read from the saved setting again.
			ForgetSortTypeForTests();
			TestTrue(TEXT("the type is kept across a restart"), SortType() == EType::Weight);
			Menu->Pick(2);
			A.Scene->Paint();
			TestTrue(TEXT("Value chosen"), SortType() == EType::Value);
			TestEqual(TEXT("the tooltip: Value"), A.Page->TipFor(SortGem(Player)), FString(TEXT("Sort by: Value")));
			ForgetSortTypeForTests();
			TestTrue(TEXT("Value kept across a restart"), SortType() == EType::Value);
		}
		const TSharedPtr<SPersonalUIMenu> Again = OpenMenu();
		if (TestTrue(TEXT("the menu a third time"), Again.IsValid()))
		{
			TestEqual(TEXT("Value's radio is filled"), Filled(Again), FString(TEXT("001")));
			Again->Pick(0);
			A.Scene->Paint();
			TestEqual(TEXT("the tooltip: Item Type"), A.Page->TipFor(SortGem(Player)), FString(TEXT("Sort by: Item Type")));
		}
	}

	// A right click on Pack Window does what it did: nothing; a left click still acts.
	{
		const int32 PackGuid = Current().Packs[1].Guid;
		SetPackOpen(PackGuid, true);
		const TSharedPtr<SPersonalUIHeading> H = Heading(PackGuid);
		const bool bWindow = PersonalUIPackWindows::IsOpen(PackGuid);
		A.Scene->Click(A.CenterOf(H->GetGems()[1]), EKeys::RightMouseButton);
		TestTrue(TEXT("a right click on Pack Window: no menu, nothing changed"), !A.Page->GetMenu().IsValid() && PersonalUIPackWindows::IsOpen(PackGuid) == bWindow);
		A.Scene->Click(A.CenterOf(Heading(PackGuid)->GetGems()[1]));
		TestTrue(TEXT("a left click on Pack Window still opens or closes it"), PersonalUIPackWindows::IsOpen(PackGuid) != bWindow);
		A.Scene->Click(A.CenterOf(Heading(PackGuid)->GetGems()[1]));
		TestTrue(TEXT("and again: as before"), PersonalUIPackWindows::IsOpen(PackGuid) == bWindow);
	}

	// Fewer than two items that may move: not available; a right click still opens the menu.
	{
		A.Server.S.Packs[2].Items.SetNum(1);
		A.Server.Show();
		const int32 Small = A.Server.S.Packs[2].Guid;
		SetPackOpen(Small, true);
		TestFalse(TEXT("one item: not available"), SortGem(Small)->IsEnabled());
		Heading(Small)->GetGemRightClicks()[0]->RightClickForTests();
		TestTrue(TEXT("one item: a right click still opens the menu"), A.Page->GetMenu().IsValid());
		A.Page->CloseTip();
		// A pack of five with four protected: one may move.
		const int32 Five = A.Server.S.Packs[1].Guid;
		TestTrue(TEXT("five items: available"), SortGem(Five)->IsEnabled());
		const TArray<int32> Items = PackOrder(Five);
		for (int32 I = 0; I < 4; ++I)
		{
			OpenPacks().SetItemProtected(Items[I], true);
		}
		TestFalse(TEXT("one of five may move: not available"), SortGem(Five)->IsEnabled());
		OpenPacks().SetItemProtected(Items[0], false);
		TestTrue(TEXT("two of five may move: available"), SortGem(Five)->IsEnabled());
		for (int32 Guid : Items)
		{
			OpenPacks().SetItemProtected(Guid, false);
		}
	}

	// While a series runs: not available, and a click starts nothing more.
	{
		const int32 PackGuid = Current().Packs[1].Guid;
		Selection().Set({A.ItemAt(Player, 0), A.ItemAt(Player, 1), A.ItemAt(Player, 3)});
		A.Server.PollsToAnswer = 3;
		PickRow(EMenuRow::MoveToPack, PackGuid);
		TestTrue(TEXT("a series runs"), IsBusy());
		TestFalse(TEXT("a running series: Sort is not available"), SortGem(Player)->IsEnabled());
		TestTrue(TEXT("a running series: the not-available body"), SortGem(Player)->GetBodyName().ToString().EndsWith(TEXT("disabled")));
		const int32 Sent = A.Server.Sent.Num();
		TestFalse(TEXT("a running series: the sort starts nothing"), SortPack(Player));
		Heading(Player)->GetGemRightClicks()[0]->RightClickForTests();
		TestTrue(TEXT("a running series: a right click still opens the menu"), A.Page->GetMenu().IsValid());
		A.Page->CloseTip();
		A.Server.Run();
		TestTrue(TEXT("the series ended with its own steps only"), !IsBusy() && A.Server.Sent.Num() == Sent + 2);
		TestTrue(TEXT("after the series: available again"), SortGem(Player)->IsEnabled());
	}
	return true;
}

// The sort as a series: the plan's moves through the queue, one per answer; protected items keep their slots; the main pack's sort
// moves only the main pack's items; a sorted pack starts nothing; the keys come from the client's objects.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackSortSeriesTest, "ACE.Personal.UI.Backpack.SortSeries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackSortSeriesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using PersonalUISort::EType;
	FFixture Fixture(TEXT("SortSeries.json"));
	FSortTypeKeeper Keeper;
	FActionScene A;
	A.Scene->Paint();

	// Two protected items keep their slots; the others are sorted into the remaining slots.
	const int32 KeptA = A.ItemAt(Player, 3), KeptB = A.ItemAt(Player, 10);
	OpenPacks().SetItemProtected(KeptA, true);
	OpenPacks().SetItemProtected(KeptB, true);
	{
		const FSortPlan Plan = PlanSort(Player, EType::ItemType);
		if (!TestTrue(TEXT("a plan for the main pack with moves"), Plan.bValid && Plan.Moves.Num() > 1 && Plan.Plan.Steps.Num() == Plan.Moves.Num()))
		{
			return false;
		}
		TestTrue(TEXT("the plan keeps the protected items' slots"), Plan.Target[3] == KeptA && Plan.Target[10] == KeptB);
		TestFalse(TEXT("no step moves a protected item"), Plan.Plan.Steps.ContainsByPredicate([&](const FStep& S) { return S.Item == KeptA || S.Item == KeptB; }));
		TestFalse(TEXT("every step is a move into the main pack"), Plan.Plan.Steps.ContainsByPredicate([](const FStep& S) { return S.Kind != EStepKind::Move || S.Target != Player; }));
		const TSet<int32> Main(PackOrder(Player));
		TestFalse(TEXT("only the main pack's items move (no side pack, no item of another pack)"), Plan.Plan.Steps.ContainsByPredicate([&](const FStep& S) { return !Main.Contains(S.Item); }));
		const TArray<TArray<int32>> SidesBefore = {PackOrder(Current().Packs[1].Guid), PackOrder(Current().Packs[2].Guid)};
		const int32 PacksBefore = Current().Packs.Num();
		// The gem's click.
		A.Scene->Click(A.CenterOf(A.Page->GetBlockHeading(Player)->GetGems()[0]));
		TestTrue(TEXT("the click starts the series"), IsBusy());
		PersonalUIBackpack::TickActions();
		TestEqual(TEXT("one step sent at a time"), A.Server.Sent.Num(), 1);
		TestEqual(TEXT("the queue's own progress text"), ProgressText(), FString::Printf(TEXT("Moving Items: 1 of %d"), Plan.Moves.Num()));
		TestEqual(TEXT("no question window"), A.Server.Asked.Num(), 0);
		A.Server.Run(2000);
		TestFalse(TEXT("the series ended"), IsBusy());
		TestEqual(TEXT("the steps sent are the planned moves"), A.Server.Sent.Num(), Plan.Moves.Num());
		TestTrue(TEXT("the server's order is the planned order"), PackOrder(Player) == Plan.Target);
		TestTrue(TEXT("the protected items are in their slots"), A.ItemAt(Player, 3) == KeptA && A.ItemAt(Player, 10) == KeptB);
		TestTrue(TEXT("the side packs are as they were"), Current().Packs.Num() == PacksBefore && PackOrder(Current().Packs[1].Guid) == SidesBefore[0] && PackOrder(Current().Packs[2].Guid) == SidesBefore[1]);
		TestEqual(TEXT("no chat line (nothing skipped)"), A.Server.ChatLines.Num(), 0);
		// Sorted: nothing more to do.
		TestEqual(TEXT("a second plan has no move"), PlanSort(Player, EType::ItemType).Moves.Num(), 0);
		const int32 Sent = A.Server.Sent.Num();
		A.Scene->Click(A.CenterOf(A.Page->GetBlockHeading(Player)->GetGems()[0]));
		TestTrue(TEXT("a second click starts nothing"), !IsBusy() && A.Server.Sent.Num() == Sent);
	}

	// Without protection the two take their sorted places too.
	OpenPacks().SetItemProtected(KeptA, false);
	OpenPacks().SetItemProtected(KeptB, false);
	{
		const FSortPlan Plan = PlanSort(Player, EType::ItemType);
		const int32 Sent = A.Server.Sent.Num();
		TestTrue(TEXT("the unprotected items need moving"), Plan.Moves.Num() >= 1 && Plan.Moves.Num() <= 2);
		TestTrue(TEXT("the sort starts"), SortPack(Player));
		A.Server.Run(2000);
		TestTrue(TEXT("the planned order again"), PackOrder(Player) == Plan.Target && A.Server.Sent.Num() == Sent + Plan.Moves.Num());
	}

	// Escape stops the series after the step in progress; a step that cannot go is skipped with the queue's chat line.
	{
		// Reversed, so every item but one has to move.
		FPersonalUIBackpackPack& Main = A.Server.S.Packs[0];
		Algo::Reverse(Main.Items);
		A.Server.Show();
		const FSortPlan Plan = PlanSort(Player, EType::ItemType);
		const int32 Sent = A.Server.Sent.Num();
		TestTrue(TEXT("a reversed pack needs many moves"), Plan.Moves.Num() > 10);
		A.Server.CannotGo.Add(Plan.Moves[1].Item);
		TestTrue(TEXT("the sort starts on the reversed pack"), SortPack(Player));
		A.Server.Run(2000);
		TestEqual(TEXT("the step that cannot go is skipped, the others sent"), A.Server.Sent.Num(), Sent + Plan.Moves.Num() - 1);
		TestTrue(TEXT("the queue's chat line for the skipped step"), A.Server.ChatLines.Num() == 1 && A.Server.ChatLines[0] == FString::Printf(TEXT("%d of %d items moved."), Plan.Moves.Num() - 1, Plan.Moves.Num()));
		A.Server.CannotGo.Reset();
		Algo::Reverse(A.Server.S.Packs[0].Items);
		A.Server.Show();
		const FSortPlan Again = PlanSort(Player, EType::ItemType);
		const int32 SentBefore = A.Server.Sent.Num();
		if (TestTrue(TEXT("a second reversed pack"), Again.Moves.Num() > 10 && SortPack(Player)))
		{
			PersonalUIBackpack::TickActions();
			Queue().Stop();
			A.Server.Run(2000);
			TestTrue(TEXT("Escape: the series ends after the step in progress"), !IsBusy() && A.Server.Sent.Num() == SentBefore + 1);
		}
	}

	// The keys come from the client's objects (no appraisal): by Weight the heaviest first; an item the client cannot describe keeps its slot.
	{
		const TArray<int32> Now = PackOrder(Player);
		const int32 Heavy = Now[20], Unknown = Now[5];
		A.EnvCopy.SortItem = [Heavy, Unknown](int32 Guid, FPersonalUISortItem& Out)
		{
			if (Guid == Unknown)
			{
				return false;
			}
			Out.Guid = Guid;
			Out.Name = FString::Printf(TEXT("Thing %08X"), uint32(Guid));
			Out.Burden = Guid == Heavy ? 900 : 10;
			return true;
		};
		PersonalUIBackpack::SetEnvForTests(&A.EnvCopy);
		A.Server.Show();
		const FSortPlan Plan = PlanSort(Player, EType::Weight);
		TestTrue(TEXT("by Weight: the heaviest item first"), Plan.bValid && Plan.Target.Num() == Now.Num() && Plan.Target[0] == Heavy);
		TestTrue(TEXT("an item with no description keeps its slot"), Plan.Target[5] == Unknown && Plan.Items[5].bFixed);
		const TArray<FString> Lines = DescribeSortPlan(Player);
		TestTrue(TEXT("sortplan: a line per item, the planned order and the number of moves"), Lines.Num() > 2 * Now.Num() && Lines.Last() == FString::Printf(TEXT("sortplan: moves %d"), Plan.Moves.Num()));
		TestEqual(TEXT("sortplan sends nothing"), IsBusy(), false);
	}
	return true;
}

// Pictures: the page with two gems on each heading (automation build 1), the heading at every step, the Sort gem's looks enlarged, the menu with each
// type chosen, the tooltip.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackSortPicturesTest, "ACE.Personal.UI.Backpack.SortPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackSortPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using PersonalUISort::EType;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("SortPictures.json"));
	FSortTypeKeeper Keeper;
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIControls::SetListInPlaceForTests(true);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetPointerForTests(TOptional<FVector2D>()); };
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	const FString Out = PictureDir() / TEXT("BackpackSort");
	TArray<FString> Summary;
	Summary.Add(TEXT("Picture | step | what it shows"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();

	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::Forget(TEXT("Menu1"));
		PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
		D.Options = FPersonalUIDeskOptions();
		const FIntPoint Screen(Css(1200.f, Step), Css(900.f, Step));
		D.SetScreen(Screen, Step);
		const int32 M = Css(24.f, Step);
		SetSortType(EType::ItemType);
		FFakeServer Server;
		Server.S = MakeActionInventory();
		Server.OtherWindow = FIntRect();
		const FPersonalUIBackpackEnv Env = Server.Env();
		PersonalUIBackpack::SetEnvForTests(&Env);
		Server.Show();
		{
			FOpenPacks& Open = OpenPacks();
			Open.SetCharacter(FOpenPacks::Key(Server.S.Server, Server.S.Character));
			for (const FPersonalUIBackpackPack& Pack : Server.S.Packs)
			{
				Open.SetOpen(Pack, Pack.bMain || Pack.Guid == Server.S.Packs[1].Guid);
				Open.SetPackProtected(Pack.Guid, false);
			}
			Open.SetShowProtected(true);
		}
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]]
			+ SOverlay::Slot()[MakeCursorFloat()];
		const FString Id = PersonalUIMenu::OpenNew(0, INDEX_NONE, FString(), TEXT("test"));
		D.MoveTo(Id, FIntPoint(Css(60.f, Step), Css(40.f, Step)));
		Render(Root, Screen);
		const TSharedRef<SPersonalUIBackpackPage> Page = PersonalUIBackpack::Pages().Last();
		auto Shot = [&](const FString& Name, const FIntRect& Area)
		{
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const FPicture Cut = Crop(Picture, Area);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, *Name), Cut);
			return Cut;
		};
		auto WindowArea = [&]() { const FIntRect W = D.Rect(Id); return FIntRect(W.Min - FIntPoint(M, M), W.Max + FIntPoint(M, M)); };
		auto HeadingArea = [&](int32 Pack, int32 Below)
		{
			const FIntRect H = RectOf(Page->GetBlockHeading(Pack));
			return FIntRect(H.Min - FIntPoint(M, M), FIntPoint(H.Max.X + M, H.Max.Y + Below));
		};

		// The heading with two gems, at every step.
		const TSharedPtr<SPersonalUIHeading> Heading = Page->GetBlockHeading(Player);
		if (!TestTrue(At + TEXT(": the main pack's heading with two gems"), Heading.IsValid() && Heading->GetGems().Num() == 2))
		{
			continue;
		}
		Shot(TEXT("Sort_Heading"), HeadingArea(Player, Css(60.f, Step)));
		{
			const FIntRect H = RectOf(Heading), G0 = RectOf(Heading->GetGems()[0]), G1 = RectOf(Heading->GetGems()[1]);
			const int32 Gem = PersonalUIScale::Px(ESize::GemSmall), Pitch = Gem + Css(10.f, Step);
			TestTrue(At + TEXT(": the gems are the small gem, one pitch apart, on the heading's middle"), G0.Width() == Gem && G0.Height() == Gem && G1.Min.X - G0.Min.X == Pitch && H.Max.X - G1.Max.X == Css(110.f, Step)
				&& FMath::Abs((G0.Min.Y + G0.Max.Y) - (H.Min.Y + H.Max.Y)) <= 1);
			Summary.Add(FString::Printf(TEXT("Sort_Heading | %d | two gems at x %d, %d (heading from %d to %d), gem %d px, pitch %d px"), Step, G0.Min.X - H.Min.X, G1.Min.X - H.Min.X,
				0, H.Width(), Gem, Pitch));
		}
		if (Step != 100)
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			continue;
		}

		// The page with two gems on each heading.
		Shot(TEXT("Sort_Page"), WindowArea());
		Summary.Add(FString::Printf(TEXT("Sort_Page | %d | the Backpack page, two blocks open, two gems on each heading"), Step));

		// The menu open with each type chosen.
		const FIntRect GemRect = RectOf(Heading->GetGems()[0]);
		const FVector2D MenuAt = FVector2D(GemRect.Min + GemRect.Size() / 2) + FVector2D(Css(4.f, Step), Css(4.f, Step));
		for (int32 T = 0; T < PersonalUISort::NumTypes; ++T)
		{
			SetSortType(EType(T));
			Render(Root, Screen);
			TestTrue(At + TEXT(": the menu opens"), Page->OpenSortMenu(MenuAt));
			const FString Name = FString::Printf(TEXT("Sort_Menu_%s"), *FString(PersonalUISort::TypeName(EType(T))).Replace(TEXT(" "), TEXT("")));
			const FPicture Cut = Shot(Name, HeadingArea(Player, Css(110.f, Step)));
			if (T == 0)
			{
				SavePng(Out / FString::Printf(TEXT("%d/Sort_Menu_ItemType_x3.png"), Step), Enlarge(Cut, 3));
			}
			const TSharedPtr<SPersonalUIMenu> Menu = Page->GetMenu();
			if (TestTrue(At + TEXT(": the menu is open for the picture"), Menu.IsValid()))
			{
				Summary.Add(FString::Printf(TEXT("%s | %d | menu %dx%d px, rows Item Type, Weight, Value, radio filled on row %d"), *Name, Step, Menu->SizePx().X, Menu->SizePx().Y,
					Menu->GetItems().IndexOfByPredicate([](const FPersonalUIMenuItem& Row) { return Row.bChecked; }) + 1));
			}
			Page->CloseTip();
		}
		SetSortType(EType::ItemType);
		Render(Root, Screen);

		// The tooltip.
		{
			const TSharedPtr<SPersonalUIGem> Gem = Page->GetBlockHeading(Player)->GetGems()[0];
			TestTrue(At + TEXT(": the tooltip opens"), Page->ShowTipFor(Gem) && Page->GetOpenTipText() == TEXT("Sort by: Item Type"));
			const FPicture Cut = Shot(TEXT("Sort_Tooltip"), HeadingArea(Player, Css(60.f, Step)));
			SavePng(Out / FString::Printf(TEXT("%d/Sort_Tooltip_x3.png"), Step), Enlarge(Cut, 3));
			Page->CloseTip();
			Summary.Add(FString::Printf(TEXT("Sort_Tooltip | %d | Sort by: Item Type"), Step));
		}
		PersonalUIMenu::CloseAll(TEXT("test"));

		// The Sort gem's looks: off, hover, held, not available, each on a heading of its own, enlarged 3 times.
		{
			struct FLook { const TCHAR* Name; TOptional<EPersonalUIPressLook> Look; bool bAvailable; };
			const FLook Looks[] = {{TEXT("off"), EPersonalUIPressLook::Ready, true}, {TEXT("hover"), EPersonalUIPressLook::Hover, true}, {TEXT("held"), EPersonalUIPressLook::Held, true},
				{TEXT("not available"), EPersonalUIPressLook::Ready, false}};
			const TSharedRef<SVerticalBox> Stack = SNew(SVerticalBox);
			TArray<TSharedPtr<SPersonalUIHeading>> Built;
			for (const FLook& Look : Looks)
			{
				TArray<FPersonalUIHeadingGem> Gems;
				FPersonalUIHeadingGem& Sort = Gems.AddDefaulted_GetRef();
				Sort.Symbol = TEXT("sort_by_item_type");
				Sort.OnClicked = FSimpleDelegate::CreateLambda([] {});
				Sort.Enabled = TAttribute<bool>(Look.bAvailable);
				FPersonalUIHeadingGem& Window = Gems.AddDefaulted_GetRef();
				Window.Symbol = TEXT("pack_window");
				Window.Enabled = TAttribute<bool>(true);
				TSharedPtr<SPersonalUIHeading> H;
				Stack->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, float(Css(14.f, Step)))
				[
					SAssignNew(H, SPersonalUIHeading).Text(FText::FromString(FString::Printf(TEXT("Sort, %s"), Look.Name))).WidthCss(420).TailCss(60).Gems(Gems).ForceLook(Look.Look)
				];
				Built.Add(H);
			}
			const FIntPoint Size(Css(480.f, Step), Css(4.f * 34.f + 40.f, Step));
			const TSharedRef<SWidget> LRoot = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().Padding(float(M), float(M), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)[SNew(SPersonalUIScaler)[Stack]];
			Render(LRoot, Size);
			const FPicture Looked = Render(LRoot, Size);
			SavePng(Out / FString::Printf(TEXT("%d/Sort_Gem_Looks.png"), Step), Looked);
			SavePng(Out / FString::Printf(TEXT("%d/Sort_Gem_Looks_x3.png"), Step), Enlarge(Looked, 3));
			TArray<FString> Bodies;
			for (const TSharedPtr<SPersonalUIHeading>& H : Built)
			{
				Bodies.Add(H->GetGems()[0]->GetBodyName().ToString());
			}
			TestTrue(At + TEXT(": four different bodies for off, hover, held and not available"), TSet<FString>(Bodies).Num() == 4 && Bodies[3].EndsWith(TEXT("disabled")));
			Summary.Add(FString::Printf(TEXT("Sort_Gem_Looks | %d | bodies: %s"), Step, *FString::Join(Bodies, TEXT(", "))));
		}
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}

// Automation build 1 (2026-12-05): the model's blink. Thwargle's numbers (0.2 s brighter, 0.2 s darker, once), the parts of the
// clicked item only, the timeline after a click on the model (bright, dark, as before, then nothing more), a second click starting
// it again for the item clicked, and no blink for a click beside the figure or with Ctrl or Shift.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackModelBlinkTest, "ACE.Personal.UI.Backpack.ModelBlink",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackModelBlinkTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpackBlink;
	// The numbers of Thwargle's blink (UACEUIGameplayBinder::TickSelectionFlash, v166).
	TestTrue(TEXT("0.4 s in all, the first 0.2 s brighter"), Seconds == 0.4 && BrightSeconds == 0.2);
	struct FCase { double T; EPhase Phase; };
	for (const FCase& C : {FCase{-0.01, EPhase::None}, FCase{0.0, EPhase::Bright}, FCase{0.19, EPhase::Bright}, FCase{0.2, EPhase::Dark}, FCase{0.39, EPhase::Dark},
		FCase{0.4, EPhase::None}, FCase{5.0, EPhase::None}})
	{
		TestEqual(FString::Printf(TEXT("the look at %.2f s"), C.T), int32(PhaseAt(C.T)), int32(C.Phase));
	}
	TestEqual(TEXT("brighter: the part's strength plus 1"), StrengthIn(EPhase::Bright, 1.f), 2.f);
	TestEqual(TEXT("darker: 0.6 of the part's strength"), StrengthIn(EPhase::Dark, 1.f), 0.6f);
	TestEqual(TEXT("no blink: the part's strength"), StrengthIn(EPhase::None, 0.14f), 0.14f);

	// The parts of an item: those of every region whose outermost worn item it is. The tunic covers the chest and the upper arms;
	// a second item stands on the upper legs.
	constexpr int32 Tunic = 0x80003001, Legs = 0x80003002;
	const TFunction<int32(int64)> Upper = [](int64 Mask) { return Mask == 0x202 || Mask == 0x808 ? 0x80003001 : Mask == 0x2040 ? 0x80003002 : 0; };
	TestEqual(TEXT("the tunic's parts: chest and upper arms"), PartsOf(Tunic, Upper), TArray<int32>({9, 10, 13}));
	TestEqual(TEXT("the second item's parts: upper legs"), PartsOf(Legs, Upper), TArray<int32>({1, 5}));
	TestEqual(TEXT("an item on no region: no parts"), PartsOf(0x80003003, Upper).Num(), 0);
	TestEqual(TEXT("no item: no parts"), PartsOf(0, Upper).Num(), 0);

	FFixture Fixture(TEXT("ModelBlink.json"));
	FActionScene A;
	int32 PartUnder = 9;
	A.EnvCopy.ModelPartAt = [&PartUnder](FVector2D) { return PartUnder; };
	A.EnvCopy.UpperWorn = Upper;
	PersonalUIBackpack::SetEnvForTests(&A.EnvCopy);
	struct FLook { TArray<int32> Parts; EPhase Phase; };
	TArray<FLook> Looks;
	SetShow([&Looks](TConstArrayView<int32> Parts, EPhase Phase) { Looks.Add({TArray<int32>(Parts), Phase}); });
	ON_SCOPE_EXIT { SetShow(FShow()); };
	auto Phases = [&Looks]()
	{
		FString Out;
		for (const FLook& L : Looks)
		{
			Out += L.Phase == EPhase::Bright ? TEXT("B") : L.Phase == EPhase::Dark ? TEXT("D") : TEXT("-");
		}
		return Out;
	};
	A.Scene->Paint();
	const TSharedPtr<SPersonalUIBackpackModelBox> Box = A.Page->GetModelHit();
	const FIntPoint Mid = A.CenterOf(A.Page->GetModelBox());
	TestFalse(TEXT("no blink before a click"), IsRunning());
	Tick();
	TestEqual(TEXT("no blink: a frame shows nothing"), Looks.Num(), 0);

	// A click on the tunic: brighter at once, darker from 0.2 s, as before from 0.4 s, then nothing more.
	A.Scene->Click(Mid);
	TestEqual(TEXT("the click selects the tunic"), Selection().Get(), TArray<int32>({Tunic}));
	TestTrue(TEXT("the tunic blinks"), IsRunning() && Item() == Tunic && Phase() == EPhase::Bright);
	TestEqual(TEXT("at the click: brighter"), Phases(), FString(TEXT("B")));
	TestEqual(TEXT("only the tunic's parts"), Looks.Num() ? Looks[0].Parts : TArray<int32>(), TArray<int32>({9, 10, 13}));
	for (int32 Frame = 0; Frame < 20; ++Frame)
	{
		A.Server.Clock += 0.005;
		Tick();
	}
	TestEqual(TEXT("to 0.1 s, 20 frames: nothing shown again"), Phases(), FString(TEXT("B")));
	A.Server.Clock += 0.11;
	Tick();
	TestEqual(TEXT("at 0.21 s: darker"), Phases(), FString(TEXT("BD")));
	TestEqual(TEXT("darker: the same parts"), Looks.Last().Parts, TArray<int32>({9, 10, 13}));
	A.Server.Clock += 0.1;
	Tick();
	TestEqual(TEXT("at 0.31 s: still darker, nothing shown again"), Phases(), FString(TEXT("BD")));
	A.Server.Clock += 0.1;
	Tick();
	TestEqual(TEXT("at 0.41 s: as before"), Phases(), FString(TEXT("BD-")));
	TestEqual(TEXT("as before: the same parts"), Looks.Last().Parts, TArray<int32>({9, 10, 13}));
	TestTrue(TEXT("the blink has ended"), !IsRunning() && Item() == 0 && Phase() == EPhase::None);
	for (int32 Frame = 0; Frame < 50; ++Frame)
	{
		A.Server.Clock += 0.05;
		Tick();
	}
	TestEqual(TEXT("after the end: nothing runs"), Phases(), FString(TEXT("BD-")));

	// A second click during a blink, on another item: the first one's parts as before, then the blink from its start for the
	// item clicked.
	Looks.Reset();
	A.Scene->Click(Mid);
	A.Server.Clock += 0.25;
	Tick();
	TestEqual(TEXT("the first blink is in its darker look"), Phases(), FString(TEXT("BD")));
	PartUnder = 1;
	A.Scene->Click(Mid);
	TestEqual(TEXT("a second click: the first as before, the second brighter"), Phases(), FString(TEXT("BD-B")));
	TestTrue(TEXT("the item clicked blinks"), IsRunning() && Item() == Legs && Phase() == EPhase::Bright);
	TestTrue(TEXT("each look on its own item's parts"), Looks.Num() == 4 && Looks[2].Parts == TArray<int32>({9, 10, 13}) && Looks[3].Parts == TArray<int32>({1, 5}));
	A.Server.Clock += 0.19;
	Tick();
	TestEqual(TEXT("0.19 s after the second click: still brighter (it started again)"), Phases(), FString(TEXT("BD-B")));
	A.Server.Clock += 0.02;
	Tick();
	A.Server.Clock += 0.2;
	Tick();
	TestEqual(TEXT("the second blink runs to its end"), Phases(), FString(TEXT("BD-BD-")));
	// The same item clicked again during its blink: from its start again.
	Looks.Reset();
	A.Scene->Click(Mid);
	A.Server.Clock += 0.3;
	Tick();
	A.Scene->Click(Mid);
	TestEqual(TEXT("the same item again: as before, then brighter"), Phases(), FString(TEXT("BD-B")));
	A.Server.Clock += 0.41;
	Tick();
	TestFalse(TEXT("ended"), IsRunning());

	// No blink: a click beside the figure, a Ctrl click and a Shift click on the item.
	Looks.Reset();
	PartUnder = INDEX_NONE;
	A.Scene->Click(Mid);
	TestTrue(TEXT("a click beside the figure: no blink"), !IsRunning() && Looks.Num() == 0);
	PartUnder = 9;
	const FGeometry G = Box->GetPaintSpaceGeometry();
	for (const bool bCtrl : {true, false})
	{
		const FVector2D At = FVector2D(Mid) + FVector2D(0.5, 0.5);
		const FPointerEvent E(0, At, At, TSet<FKey>({EKeys::LeftMouseButton}), EKeys::LeftMouseButton, 0.f, FModifierKeysState(!bCtrl, false, bCtrl, false, false, false, false, false, false));
		Box->OnMouseButtonDown(G, E);
		Box->OnMouseButtonUp(G, E);
		TestTrue(bCtrl ? TEXT("a Ctrl click: no blink") : TEXT("a Shift click: no blink"), !IsRunning() && Looks.Num() == 0);
	}
	// The rig going ends a blink at once.
	A.Scene->Click(Mid);
	Stop();
	TestTrue(TEXT("stopped: as before, nothing runs"), !IsRunning() && Phases() == TEXT("B-"));
	return true;
}

// Automation build 1: the blink on a real character from the retail DAT files on the page's rig. Only the materials of the given
// part are replaced, with the strength of each look; the picture gets darker and brighter on that part and stays elsewhere; the
// part's own materials come back. Pictures: the model as before and in the blink's two looks.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackModelBlinkFigureTest, "ACE.Personal.UI.Backpack.ModelBlinkFigure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackModelBlinkFigureTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpackRig;
	using PersonalUIBackpackBlink::EPhase;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No rendering here: the blink on a figure is checked in the -RenderOffscreen group."));
		return true;
	}
	UWorld::InitializationValues Values;
	Values.AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	World->SetGameInstance(GI);
	GI->Init();
	FRig Rig;
	PersonalUIBackpackBlink::FPartShade Shade;
	ON_SCOPE_EXIT
	{
		Shade.Restore();
		Rig.Release();
		GI->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	UACEDatSubsystem* Dat = GI->GetSubsystem<UACEDatSubsystem>();
	if (!Dat || !Dat->LoadDatDirectory(ACETestDatDirectory()))
	{
		AddInfo(TEXT("No retail DAT files on this computer: skipped."));
		return true;
	}
	UACEUIResourceResolver* R = NewObject<UACEUIResourceResolver>();
	R->Initialize(Dat);
	FACECharacterCreation Creation;
	FString Error;
	if (!TestTrue(TEXT("character creation read from the DAT files"), Creation.Load(*Dat->GetPortalDat(), Error)))
	{
		return false;
	}
	Creation.SelectHeritage(1);
	TArray<uint32> Sexes;
	Creation.Heritage()->Sexes.GetKeys(Sexes);
	Sexes.Sort();
	Creation.SelectSex(Sexes.Num() ? Sexes[0] : 1);
	FACEWorldObject Object;
	if (!TestTrue(TEXT("a human's appearance"), Creation.BuildAppearance(Object)) || !TestTrue(TEXT("the rig"), Rig.Ensure(World))
		|| !TestTrue(TEXT("put on the rig"), Rig.Apply(Object, R->ResolvePaperDollAnimation(1))))
	{
		return false;
	}
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
	const UACECharacterAppearanceComponent* Appearance = Rig.GetActor()->FindComponentByClass<UACECharacterAppearanceComponent>();
	constexpr int32 Chest = 9;
	// Every part's materials as they are.
	auto Materials = [Appearance]()
	{
		TArray<TArray<UMaterialInterface*>> Out;
		for (int32 Part = 0; Part < Appearance->GetPartCount(); ++Part)
		{
			TArray<UMaterialInterface*>& Of = Out.AddDefaulted_GetRef();
			if (const UPrimitiveComponent* Mesh = Cast<UPrimitiveComponent>(Appearance->GetPartMesh(Part)))
			{
				for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
				{
					Of.Add(Mesh->GetMaterial(Index));
				}
			}
		}
		return Out;
	};
	auto Capture = [&]()
	{
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			World->Tick(LEVELTICK_All, 1.f / 30.f);
			Rig.CaptureAgain();
			FlushRenderingCommands();
		}
		TArray<FLinearColor> Pixels;
		Rig.GetTarget()->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Pixels);
		return Pixels;
	};
	const FString Out = PictureDir() / TEXT("BackpackAuto1/100");
	auto Save = [&Out](const TCHAR* Name, const TArray<FLinearColor>& Pixels)
	{
		// As the page draws it: premultiplied over the box's dark ground (the capture stores the opacity inverted).
		FPicture Shot;
		Shot.W = TargetW;
		Shot.H = TargetH;
		Shot.Pixels.SetNumUninitialized(Pixels.Num());
		const FLinearColor Ground(FColor(0x1F, 0x1F, 0x22));
		for (int32 I = 0; I < Pixels.Num(); ++I)
		{
			const FLinearColor& C = Pixels[I];
			const float Cover = FMath::Clamp(1.f - C.A, 0.f, 1.f);
			Shot.Pixels[I] = FLinearColor(C.R + Ground.R * (1.f - Cover), C.G + Ground.G * (1.f - Cover), C.B + Ground.B * (1.f - Cover), 1.f).ToFColor(true);
		}
		SavePng(Out / Name, Shot);
	};
	const TArray<TArray<UMaterialInterface*>> Before = Materials();
	if (!TestTrue(TEXT("the chest is a part with materials"), Before.IsValidIndex(Chest) && Before[Chest].Num() > 0))
	{
		return false;
	}
	const TArray<FLinearColor> Rest = Capture();
	if (!TestEqual(TEXT("the picture's size"), Rest.Num(), TargetW * TargetH))
	{
		return false;
	}
	Save(TEXT("Model_Rest.png"), Rest);
	// Which sampled pixels show the chest, which another part (every 4th pixel each way).
	TArray<int32> OnChest, OnOther;
	for (int32 Y = 2; Y < TargetH; Y += 4)
	{
		for (int32 X = 2; X < TargetW; X += 4)
		{
			const int32 Part = Rig.PartAt(FVector2D((X + 0.5) / TargetW, (Y + 0.5) / TargetH));
			if (Part != INDEX_NONE)
			{
				(Part == Chest ? OnChest : OnOther).Add(Y * TargetW + X);
			}
		}
	}
	TestTrue(TEXT("the chest and the other parts are in the picture"), OnChest.Num() > 50 && OnOther.Num() > 200);
	auto Mean = [](const TArray<FLinearColor>& Pixels, const TArray<int32>& At)
	{
		double Sum = 0.0;
		for (const int32 I : At)
		{
			Sum += Pixels[I].R + Pixels[I].G + Pixels[I].B;
		}
		return At.Num() ? Sum / At.Num() : 0.0;
	};
	const double RestChest = Mean(Rest, OnChest), RestOther = Mean(Rest, OnOther);

	// A look: only the chest's materials are others, each a copy with the look's strength.
	auto CheckLook = [&](EPhase Phase, const TCHAR* Name)
	{
		Shade.Show(Rig.GetActor(), {Chest}, Phase);
		const TArray<TArray<UMaterialInterface*>> Now = Materials();
		bool bOthersSame = true, bChestCopies = true;
		for (int32 Part = 0; Part < Now.Num(); ++Part)
		{
			for (int32 Index = 0; Index < Now[Part].Num(); ++Index)
			{
				if (Part != Chest)
				{
					bOthersSame &= Now[Part][Index] == Before[Part][Index];
					continue;
				}
				float Base = 1.f, Value = -1.f;
				Before[Part][Index]->GetScalarParameterValue(TEXT("EmissiveStrength"), Base);
				const UMaterialInstanceDynamic* Copy = Cast<UMaterialInstanceDynamic>(Now[Part][Index]);
				bChestCopies &= Copy && Now[Part][Index] != Before[Part][Index] && Copy->GetScalarParameterValue(TEXT("EmissiveStrength"), Value)
					&& FMath::IsNearlyEqual(Value, PersonalUIBackpackBlink::StrengthIn(Phase, Base), 1.0e-4f);
			}
		}
		TestTrue(FString::Printf(TEXT("%s: every other part keeps its materials"), Name), bOthersSame);
		TestTrue(FString::Printf(TEXT("%s: the chest's materials are copies with the look's strength"), Name), bChestCopies);
		TestEqual(FString::Printf(TEXT("%s: one copy for each material of the chest"), Name), Shade.NumSlots(), Before[Chest].Num());
		return Capture();
	};
	const TArray<FLinearColor> Dark = CheckLook(EPhase::Dark, TEXT("darker"));
	Save(TEXT("Model_Dark.png"), Dark);
	const double DarkChest = Mean(Dark, OnChest), DarkOther = Mean(Dark, OnOther);
	TestTrue(TEXT("darker: the chest is darker in the picture"), DarkChest < RestChest * 0.9);
	TestTrue(TEXT("darker: the other parts stay as they were"), FMath::Abs(DarkOther - RestOther) <= RestOther * 0.03);
	const TArray<FLinearColor> Bright = CheckLook(EPhase::Bright, TEXT("brighter"));
	Save(TEXT("Model_Bright.png"), Bright);
	const double BrightChest = Mean(Bright, OnChest), BrightOther = Mean(Bright, OnOther);
	TestTrue(TEXT("brighter: the chest is brighter in the picture"), BrightChest > RestChest * 1.1);
	TestTrue(TEXT("brighter: the other parts stay as they were"), FMath::Abs(BrightOther - RestOther) <= RestOther * 0.03);
	// As before.
	Shade.Show(Rig.GetActor(), {Chest}, EPhase::None);
	TestEqual(TEXT("as before: no copies kept"), Shade.NumSlots(), 0);
	TestTrue(TEXT("as before: every part has its own materials"), Materials() == Before);
	const TArray<FLinearColor> Again = Capture();
	TestTrue(TEXT("as before: the picture as it was"), FMath::Abs(Mean(Again, OnChest) - RestChest) <= RestChest * 0.01 && FMath::Abs(Mean(Again, OnOther) - RestOther) <= RestOther * 0.01);
	AddInfo(FString::Printf(TEXT("the chest's brightness in the picture (%d sampled pixels): darker %.2f of as before, brighter %.2f; the other parts (%d pixels): %.3f and %.3f; %d materials on the chest"),
		OnChest.Num(), RestChest > 0.0 ? DarkChest / RestChest : 0.0, RestChest > 0.0 ? BrightChest / RestChest : 0.0, OnOther.Num(),
		RestOther > 0.0 ? DarkOther / RestOther : 0.0, RestOther > 0.0 ? BrightOther / RestOther : 0.0, Before[Chest].Num()));
	return true;
}

// Automation build 1: pictures. The heading with two gems at every step; at 100% the page, and the large gems (Autopack since
// 2026-12-08, Global Inventory, Give Selected, Give All, Show Protected Items) not available and available, enlarged 3 times.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackAuto1PicturesTest, "ACE.Personal.UI.Backpack.Auto1Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackAuto1PicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("Auto1Pictures.json"));
	FSortTypeKeeper Keeper;
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIControls::SetListInPlaceForTests(true);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetPointerForTests(TOptional<FVector2D>()); };
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	const FString Out = PictureDir() / TEXT("BackpackAuto1");
	TArray<FString> Summary;
	Summary.Add(TEXT("Picture | step | what it shows"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::Forget(TEXT("Menu1"));
		PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
		D.Options = FPersonalUIDeskOptions();
		const FIntPoint Screen(Css(1200.f, Step), Css(900.f, Step));
		D.SetScreen(Screen, Step);
		const int32 M = Css(24.f, Step);
		PersonalUIBackpack::SetSortType(PersonalUISort::EType::ItemType);
		FFakeServer Server;
		Server.S = MakeActionInventory();
		Server.OtherWindow = FIntRect();
		const FPersonalUIBackpackEnv Env = Server.Env();
		PersonalUIBackpack::SetEnvForTests(&Env);
		Server.Show();
		{
			FOpenPacks& Open = OpenPacks();
			Open.SetCharacter(FOpenPacks::Key(Server.S.Server, Server.S.Character));
			for (const FPersonalUIBackpackPack& Pack : Server.S.Packs)
			{
				Open.SetOpen(Pack, Pack.bMain || Pack.Guid == Server.S.Packs[1].Guid);
				Open.SetPackProtected(Pack.Guid, false);
			}
			Open.SetShowProtected(true);
		}
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]]
			+ SOverlay::Slot()[MakeCursorFloat()];
		const FString Id = PersonalUIMenu::OpenNew(0, INDEX_NONE, FString(), TEXT("test"));
		D.MoveTo(Id, FIntPoint(Css(60.f, Step), Css(40.f, Step)));
		Render(Root, Screen);
		const TSharedRef<SPersonalUIBackpackPage> Page = PersonalUIBackpack::Pages().Last();
		auto Shot = [&](const FString& Name, const FIntRect& Area)
		{
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const FPicture Cut = Crop(Picture, Area);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, *Name), Cut);
			return Cut;
		};
		// The heading with two gems, at every step: Sort and Pack Window in the last two of the old places, the tail after them.
		const TSharedPtr<SPersonalUIHeading> Heading = Page->GetBlockHeading(Player);
		if (!TestTrue(At + TEXT(": the main pack's heading with two gems"), Heading.IsValid() && Heading->GetGems().Num() == 2))
		{
			continue;
		}
		{
			const FIntRect H = RectOf(Heading), G0 = RectOf(Heading->GetGems()[0]), G1 = RectOf(Heading->GetGems()[1]);
			Shot(TEXT("Auto1_Heading"), FIntRect(H.Min - FIntPoint(M, M), FIntPoint(H.Max.X + M, H.Max.Y + Css(60.f, Step))));
			const int32 Gem = PersonalUIScale::Px(ESize::GemSmall), Pitch = Gem + Css(10.f, Step);
			TestTrue(At + TEXT(": Pack Window ends where the tail of 110 starts, Sort one pitch before it"), H.Max.X - G1.Max.X == Css(110.f, Step) && G1.Min.X - G0.Min.X == Pitch);
			Summary.Add(FString::Printf(TEXT("Auto1_Heading | %d | Sort at x %d, Pack Window at x %d, heading %d wide, tail %d px"), Step, G0.Min.X - H.Min.X, G1.Min.X - H.Min.X, H.Width(), H.Max.X - G1.Max.X));
		}
		if (Step != 100)
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			continue;
		}
		const FIntRect W = D.Rect(Id);
		Shot(TEXT("Auto1_Page"), FIntRect(W.Min - FIntPoint(M, M), W.Max + FIntPoint(M, M)));
		Summary.Add(FString::Printf(TEXT("Auto1_Page | %d | the Backpack page, two blocks open, two gems on each heading"), Step));
		// The large gems: nothing selected and no vendor; then a target, a vendor and a selected pack item.
		FIntRect Row = RectOf(Page->GetLargeGem(0));
		for (int32 I = 1; I < 5; ++I)
		{
			Row.Union(RectOf(Page->GetLargeGem(I)));
		}
		const FIntRect RowArea(Row.Min - FIntPoint(M / 2, M / 2), Row.Max + FIntPoint(M / 2, M / 2));
		PersonalUIBackpack::Selection().Clear();
		const FPicture Off = Shot(TEXT("Auto1_LargeGems"), RowArea);
		SavePng(Out / FString::Printf(TEXT("%d/Auto1_LargeGems_x3.png"), Step), Enlarge(Off, 3));
		TestTrue(At + TEXT(": Give Selected and Give All drawn not available (Global Inventory available, plan 43)"), Page->GetLargeGem(1)->IsEnabled() && !Page->GetLargeGem(2)->IsEnabled() && !Page->GetLargeGem(3)->IsEnabled());
		Server.WorldPlayer = OtherPlayer;
		PersonalUIBackpack::SelectTarget();
		Server.bVendor = true;
		PersonalUIBackpack::ItemClicked(Server.S.Packs[0].Items[0].Guid, false, false);
		const FPicture On = Shot(TEXT("Auto1_LargeGems_Available"), RowArea);
		SavePng(Out / FString::Printf(TEXT("%d/Auto1_LargeGems_Available_x3.png"), Step), Enlarge(On, 3));
		TestTrue(At + TEXT(": all available (plan 43)"), Page->GetLargeGem(0)->IsEnabled() && Page->GetLargeGem(1)->IsEnabled() && Page->GetLargeGem(2)->IsEnabled() && Page->GetLargeGem(3)->IsEnabled() && Page->GetLargeGem(4)->IsEnabled());
		TArray<FString> Names;
		for (int32 I = 0; I < 5; ++I)
		{
			Names.Add(FString::Printf(TEXT("%s (%s) at x %d"), *Page->TipFor(Page->GetLargeGem(I)), *Page->GetLargeGem(I)->GetSymbolName().ToString(), RectOf(Page->GetLargeGem(I)).Min.X - Row.Min.X));
		}
		Summary.Add(FString::Printf(TEXT("Auto1_LargeGems | %d | %s"), Step, *FString::Join(Names, TEXT("; "))));
		Server.bVendor = false;
		Server.WorldPlayer = 0;
		PersonalUIBackpack::ResetActions();
		PersonalUIMenu::CloseAll(TEXT("test"));
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	return true;
}

// Automation build 2: the Ratings line's two gems as toggles (their looks, tooltips and state kept per character), and pictures at
// 100%: the Ratings line with the two gems off and on (also enlarged 3 times) and the question window Buy Spell Components?.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackAuto2GemsTest, "ACE.Personal.UI.Backpack.Auto2Gems",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackAuto2GemsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using PersonalUIBackpack::EAuto;
	FFixture Fixture(TEXT("Auto2Gems.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const bool bPictures = !GUsingNullRHI && FApp::CanEverRender();
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	const FString Out = PictureDir() / TEXT("BackpackAuto2");
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const int32 Step = 100;
	PersonalUIScale::SetTestStep(Step);
	const FIntPoint Screen(Css(1200.f, Step), Css(900.f, Step));
	D.Options = FPersonalUIDeskOptions();
	D.SetScreen(Screen, Step);
	FFakeServer Server;
	Server.S = MakeActionInventory();
	Server.OtherWindow = FIntRect();
	const FPersonalUIBackpackEnv Env = Server.Env();
	PersonalUIBackpack::SetEnvForTests(&Env);
	Server.Show();
	OpenPacks().SetCharacter(FOpenPacks::Key(Server.S.Server, Server.S.Character));
	const TSharedRef<SWidget> Root = SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
		+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
	const FString Id = PersonalUIMenu::OpenNew(0, INDEX_NONE, FString(), TEXT("test"));
	D.MoveTo(Id, FIntPoint(Css(60.f, Step), Css(40.f, Step)));
	if (bPictures)
	{
		Render(Root, Screen);
	}
	const TSharedRef<SPersonalUIBackpackPage> Page = PersonalUIBackpack::Pages().Last();
	const TSharedPtr<SPersonalUIHeading> Heading = Page->GetRatingsHeading();
	if (!TestTrue(TEXT("The Ratings line with two gems"), Heading.IsValid() && Heading->GetGems().Num() == 2))
	{
		return true;
	}
	const TSharedPtr<SPersonalUIGem> Combine = Heading->GetGems()[0], Recharge = Heading->GetGems()[1];
	// Off at first, available, each with its name as its tooltip.
	TestEqual(TEXT("The first gem's tooltip"), Page->TipFor(Combine), FString(TEXT("Auto Combine")));
	TestEqual(TEXT("The second gem's tooltip"), Page->TipFor(Recharge), FString(TEXT("Recharge Equipment")));
	TestTrue(TEXT("Both gems are available"), Combine->IsEnabled() && Recharge->IsEnabled());
	TestTrue(TEXT("Both are off at first"), !Combine->IsOn() && !Recharge->IsOn() && !PersonalUIAuto::IsOn(EAuto::Combine) && !PersonalUIAuto::IsOn(EAuto::Recharge));
	TestFalse(TEXT("Off: not the green body"), Combine->GetBodyName().ToString().Contains(TEXT("_on")));
	const FString BodyOff = Combine->GetBodyName().ToString();
	const FIntRect H = bPictures ? RectOf(Heading) : FIntRect();
	const int32 M = Css(12.f, Step);
	auto Shot = [&](const FString& Name, const FIntRect& Area)
	{
		Render(Root, Screen);
		const FPicture Cut = Crop(Render(Root, Screen), Area);
		SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, *Name), Cut);
		SavePng(Out / FString::Printf(TEXT("%d/%s_x3.png"), Step, *Name), Enlarge(Cut, 3));
	};
	if (bPictures)
	{
		Shot(TEXT("Auto2_Ratings_Off"), FIntRect(H.Min - FIntPoint(M, M), H.Max + FIntPoint(M, M)));
	}
	// A click turns each on by itself: green while on, kept for the character.
	Combine->Click();
	TestTrue(TEXT("A click turns Auto Combine on, Recharge Equipment stays off"), Combine->IsOn() && PersonalUIAuto::IsOn(EAuto::Combine) && !Recharge->IsOn());
	TestTrue(TEXT("On: the on body, another than off"), Combine->GetBodyName().ToString().Contains(TEXT("_on")) && Combine->GetBodyName().ToString() != BodyOff);
	Recharge->Click();
	TestTrue(TEXT("A click turns Recharge Equipment on"), Recharge->IsOn() && PersonalUIAuto::IsOn(EAuto::Recharge));
	if (bPictures)
	{
		Shot(TEXT("Auto2_Ratings_On"), FIntRect(H.Min - FIntPoint(M, M), H.Max + FIntPoint(M, M)));
	}
	// Kept per character in the file: this character on, another one off.
	{
		FOpenPacks Read;
		TestTrue(TEXT("The state is in the file"), Read.Load(SavePath()));
		Read.SetCharacter(FOpenPacks::Key(Server.S.Server, Server.S.Character));
		TestTrue(TEXT("Both kept on for the character"), Read.IsAuto(EAuto::Combine) && Read.IsAuto(EAuto::Recharge) && !Read.IsAuto(EAuto::BuyComponents));
		Read.SetCharacter(FOpenPacks::Key(Server.S.Server, TEXT("Someone Else")));
		TestTrue(TEXT("Another character starts with all three off"), !Read.IsAuto(EAuto::Combine) && !Read.IsAuto(EAuto::Recharge) && !Read.IsAuto(EAuto::BuyComponents));
	}
	Combine->Click();
	Recharge->Click();
	TestTrue(TEXT("A second click turns each off"), !PersonalUIAuto::IsOn(EAuto::Combine) && !PersonalUIAuto::IsOn(EAuto::Recharge));
	PersonalUIMenu::CloseAll(TEXT("test"));

	// The question window: its text, Yes at the left and No at the right.
	const FPersonalUIConfirmForm Form = PersonalUIBackpack::BuyComponentsForm();
	TestEqual(TEXT("The question"), Form.Text, FString(TEXT("Buy Spell Components?")));
	const TSharedRef<SPersonalUIConfirm> Question = SNew(SPersonalUIConfirm).Form(Form);
	if (bPictures)
	{
		const TSharedRef<SWidget> QuestionRoot = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SPersonalUIScaler)[Question]];
		Render(QuestionRoot, Screen);
		const FPicture Picture = Render(QuestionRoot, Screen);
		const FIntRect Q = RectOf(Question);
		SavePng(Out / FString::Printf(TEXT("%d/Auto2_Question.png"), Step), Crop(Picture, FIntRect(Q.Min - FIntPoint(2 * M, 2 * M), Q.Max + FIntPoint(2 * M, 2 * M))));
		const TArray<TSharedPtr<SPersonalUIButton>>& Buttons = Question->GetButtons();
		if (TestEqual(TEXT("The question has two buttons"), Buttons.Num(), 2))
		{
			TestTrue(TEXT("The first button is at the left of the second"), RectOf(Buttons[0]).Max.X <= RectOf(Buttons[1]).Min.X);
		}
	}
	TestTrue(TEXT("Yes at the left, No at the right; Escape answers No"), Form.ShownButtons() == TArray<FString>{TEXT("Yes"), TEXT("No")} && Form.Cancel == TEXT("No"));
	return true;
}

// Automation build 3 second changes (gvbz, 2026-12-05): a side pack let go over the world is dropped on the ground. The rules alone: an
// empty pack at once, one that holds anything (or whose contents are not known) after the question, a protected pack the same, a focus
// sent with no question, the main backpack never, over a creature or another object nothing, never into another pack. On the page and
// from the main pack's window's row: the question's words and buttons, No, Yes, the pack's window closed, the server's refusal with no
// count line, and reordering inside the column as before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowPackGroundTest, "ACE.Personal.UI.PackWindow.PackGround",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowPackGroundTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("PackGround.json"));
	const FIntPoint GroundAt(1300, 950);
	// The rules alone.
	{
		FPersonalUIBackpackSnapshot S = MakeInventory();
		FOpenPacks State;
		const int32 Full = S.Packs[1].Guid, Empty = S.Packs[2].Guid, Focus = S.Packs[3].Guid, Protected = S.Packs[4].Guid;
		S.Packs[2].Items.Reset();
		S.Packs[3].Items.Reset();
		S.Packs[3].bFocus = true;
		State.SetPackProtected(Protected, true);
		FDropTarget Ground;
		Ground.Kind = EDropKind::Ground;
		FItemFacts Facts;
		FPackDropPlan Plan = PlanPackDrop(S, State, Full, Ground, Facts);
		TestTrue(TEXT("a pack with items over the world: the pack itself onto the ground, after the question"), Plan.Kind == EPackDrop::Ground && Plan.bAsk && Plan.Plan.Steps.Num() == 1
			&& Plan.Plan.Steps[0].Kind == EStepKind::PackGround && Plan.Plan.Steps[0].Item == Full && Plan.Plan.Series == ESeries::Drop);
		Plan = PlanPackDrop(S, State, Empty, Ground, Facts);
		TestTrue(TEXT("an empty pack: at once"), Plan.Kind == EPackDrop::Ground && !Plan.bAsk && Plan.Plan.Steps.Num() == 1 && Plan.Plan.Steps[0].Item == Empty);
		Facts.ContentsKnown = [Empty](int32 Pack) { return Pack != Empty; };
		TestTrue(TEXT("an empty-looking pack whose contents are not known: it asks"), PlanPackDrop(S, State, Empty, Ground, Facts).bAsk);
		Facts.ContentsKnown = [](int32) { return true; };
		TestFalse(TEXT("known to be empty: no question"), PlanPackDrop(S, State, Empty, Ground, Facts).bAsk);
		Plan = PlanPackDrop(S, State, Protected, Ground, Facts);
		TestTrue(TEXT("a protected pack with items: dropped the same way, with the same question"), Plan.Kind == EPackDrop::Ground && Plan.bAsk && Plan.Plan.Steps.Num() == 1
			&& Plan.Plan.Steps[0].Item == Protected);
		S.Packs[S.PackIndex(Protected)].Items.Reset();
		Plan = PlanPackDrop(S, State, Protected, Ground, Facts);
		TestTrue(TEXT("a protected empty pack: at once"), Plan.Kind == EPackDrop::Ground && !Plan.bAsk);
		Plan = PlanPackDrop(S, State, Focus, Ground, Facts);
		TestTrue(TEXT("a focus: sent with no question (the server refuses it)"), Plan.Kind == EPackDrop::Ground && !Plan.bAsk && Plan.Plan.Steps.Num() == 1);
		TestEqual(TEXT("the main backpack: never"), PlanPackDrop(S, State, S.Packs[0].Guid, Ground, Facts).Kind, EPackDrop::None);
		FDropTarget Creature;
		Creature.Kind = EDropKind::Creature;
		Creature.Creature = Npc;
		FDropTarget Object;
		Object.Kind = EDropKind::WorldObject;
		TestTrue(TEXT("over a creature or another object: nothing"), PlanPackDrop(S, State, Full, Creature, Facts).Kind == EPackDrop::None
			&& PlanPackDrop(S, State, Full, Object, Facts).Kind == EPackDrop::None);
		// Never into another pack: an empty pack onto a side pack's slot or onto a pack of the column is not moved into it.
		FDropTarget Slot;
		Slot.Kind = EDropKind::PackSlot;
		Slot.Pack = Full;
		Slot.Slot = 0;
		FDropTarget OnPack;
		OnPack.Kind = EDropKind::Pack;
		OnPack.Pack = Full;
		TestTrue(TEXT("a pack is never put into another pack"), PlanPackDrop(S, State, Empty, Slot, Facts).Plan.Steps.Num() == 0 && PlanPackDrop(S, State, Empty, OnPack, Facts).Plan.Steps.Num() == 0);
		TestEqual(TEXT("the question's words"), PackDropQuestion(TEXT("Loot Sack")), FString(TEXT("Drop Loot Sack and Its Contents?")));
		const FPersonalUIConfirmForm Form = PackDropForm(TEXT("Loot Sack"));
		TestTrue(TEXT("the question window: Yes at the left, No at the right, Escape answers No"), Form.Text == TEXT("Drop Loot Sack and Its Contents?") && Form.Buttons == TArray<FString>({TEXT("Yes"), TEXT("No")})
			&& Form.Cancel == TEXT("No"));
		TestEqual(TEXT("the step's words in the log"), Plan.Plan.Steps[0].Describe(), FString::Printf(TEXT("pack 0x%08X onto the ground"), uint32(Focus)));
	}

	// On the page.
	FActionScene A;
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	A.Server.S.PackPlaces = 7;
	A.Server.Show();
	A.Scene->Paint();
	const int32 Sack = Current().Packs[1].Guid, Second = Current().Packs[2].Guid, Third = Current().Packs[3].Guid, Fourth = Current().Packs[4].Guid;
	RenamePack(Sack, TEXT("Loot"));
	A.Scene->Paint();
	const FString SackName = Current().FindPack(Sack)->Name;
	TestEqual(TEXT("the pack's name as the column shows it"), SackName, FString(TEXT("Loot")));
	const int32 InSack = Current().FindPack(Sack)->Items.Num();
	TestTrue(TEXT("the pack holds items"), InSack > 0);
	const TSharedPtr<SPersonalUIPackWindow> SackWindow = OpenPackWindow(A, Sack, FIntPoint(1050, 450));
	TestTrue(TEXT("its pack window is open"), SackWindow.IsValid() && PersonalUIPackWindows::IsOpen(Sack));
	// With items: the question; nothing sent before the answer; No leaves it where it was.
	BeginPackDrag(Sack, FVector2D(A.CenterOf(A.Page->GetColumnPlace(1))));
	DragTo(FVector2D(GroundAt));
	TestTrue(TEXT("over the world: no outline on the page"), DragTarget().Kind == EDropKind::None);
	DropAt(FVector2D(GroundAt));
	TestEqual(TEXT("a pack with items onto the ground: one question"), A.Server.Asked.Num(), 1);
	TestEqual(TEXT("the question, with the pack's own name"), A.Server.Asked.Num() ? A.Server.Asked[0].Text : FString(), FString(TEXT("Drop Loot and Its Contents?")));
	TestEqual(TEXT("its buttons"), A.Server.Asked.Num() ? FString::Join(A.Server.Asked[0].Buttons, TEXT(", ")) : FString(), FString(TEXT("Yes, No")));
	TestTrue(TEXT("nothing sent before the answer"), A.Server.Sent.Num() == 0 && !IsBusy());
	if (A.Server.Answer) A.Server.Answer(TEXT("No"));
	A.Server.Run();
	TestTrue(TEXT("No: the pack stays where it was, with its items"), A.Server.Sent.Num() == 0 && Current().PackIndex(Sack) == 1 && Current().FindPack(Sack)->Items.Num() == InSack);
	TestTrue(TEXT("No: its window stays open"), PersonalUIPackWindows::IsOpen(Sack));
	// Yes: the pack itself is dropped, in one step; its items are not moved one by one; its window closes.
	BeginPackDrag(Sack, FVector2D(A.CenterOf(A.Page->GetColumnPlace(1))));
	DropAt(FVector2D(GroundAt));
	TestEqual(TEXT("asked again"), A.Server.Asked.Num(), 2);
	if (A.Server.Answer) A.Server.Answer(TEXT("Yes"));
	A.Server.Run();
	TestEqual(TEXT("Yes: one step, the pack onto the ground"), StepsOf(A.Server.Sent), MakeStep(EStepKind::PackGround, Sack).Describe());
	TestTrue(TEXT("the pack left the character"), Current().FindPack(Sack) == nullptr && Current().PackIndex(Second) == 1);
	PersonalUIPackWindows::Tick();
	A.Scene->Paint();
	TestFalse(TEXT("its pack window closed"), PersonalUIPackWindows::IsOpen(Sack));
	TestEqual(TEXT("no chat line"), A.Server.ChatLines.Num(), 0);
	A.Server.Sent.Reset();
	// An empty pack: at once, no question.
	A.Server.S.Packs[A.Server.S.PackIndex(Second)].Items.Reset();
	A.Server.Show();
	A.Scene->Paint();
	BeginPackDrag(Second, FVector2D(A.CenterOf(A.Page->GetColumnPlace(1))));
	DropAt(FVector2D(GroundAt));
	TestEqual(TEXT("an empty pack: no question"), A.Server.Asked.Num(), 2);
	A.Server.Run();
	TestTrue(TEXT("an empty pack: dropped at once"), StepsOf(A.Server.Sent) == MakeStep(EStepKind::PackGround, Second).Describe() && Current().FindPack(Second) == nullptr);
	A.Server.Sent.Reset();
	// A protected pack with items: the same question, then dropped (a drop by hand is not automation).
	SetPackProtected(Third, true);
	A.Scene->Paint();
	BeginPackDrag(Third, FVector2D(A.CenterOf(A.Page->GetColumnPlace(1))));
	DropAt(FVector2D(GroundAt));
	TestEqual(TEXT("a protected pack: the same question"), A.Server.Asked.Num() == 3 ? A.Server.Asked[2].Text : FString(), PackDropQuestion(Current().FindPack(Third) ? Current().FindPack(Third)->Name : FString()));
	if (A.Server.Answer) A.Server.Answer(TEXT("Yes"));
	A.Server.Run();
	TestTrue(TEXT("a protected pack: dropped"), A.Server.Sent.Num() == 1 && Current().FindPack(Third) == nullptr);
	A.Server.Sent.Reset();
	// What the server refuses stays where it was: the step is asked of the server, and no count line follows (the server's own line does).
	A.Server.Refuse.Add(Fourth);
	BeginPackDrag(Fourth, FVector2D(A.CenterOf(A.Page->GetColumnPlace(1))));
	DropAt(FVector2D(GroundAt));
	if (A.Server.Answer) A.Server.Answer(TEXT("Yes"));
	A.Server.Run();
	TestTrue(TEXT("refused by the server: asked of it, the pack stays"), A.Server.Sent.Num() == 1 && Current().FindPack(Fourth) != nullptr);
	TestEqual(TEXT("refused: no count line of the series"), A.Server.ChatLines.Num(), 0);
	A.Server.Refuse.Remove(Fourth);
	A.Server.Sent.Reset();
	// Over another window, a creature or an object of the world: nothing.
	const int32 AskedBefore = A.Server.Asked.Num();
	for (const FIntPoint At : {FIntPoint(10, 10), FIntPoint(1450, 25), FIntPoint(1550, 25)})
	{
		BeginPackDrag(Fourth, FVector2D(A.CenterOf(A.Page->GetColumnPlace(1))));
		DropAt(FVector2D(At));
		A.Server.Run();
	}
	TestTrue(TEXT("another window, a creature, an object: nothing"), A.Server.Sent.Num() == 0 && A.Server.Asked.Num() == AskedBefore);
	// Reordering by a drag inside the column stays.
	const int32 Last = Current().Packs.Last().Guid;
	if (TestTrue(TEXT("two side packs left to reorder"), Current().Packs.Num() >= 3 && Last != Fourth))
	{
		BeginPackDrag(Fourth, FVector2D(A.CenterOf(A.Page->GetColumnPlace(1))));
		DropAt(FVector2D(A.CenterOf(A.Page->GetColumnPlace(2))));
		A.Server.Run();
		TestTrue(TEXT("inside the column: it moves to that place, no question"), A.Server.Sent.Num() == 1 && A.Server.Sent[0].Kind == EStepKind::PackOrder && Current().PackIndex(Fourth) == 2
			&& A.Server.Asked.Num() == AskedBefore);
		A.Server.Sent.Reset();
	}
	// From the main pack's window's row of packs: the same.
	const TSharedPtr<SPersonalUIPackWindow> MainWindow = OpenPackWindow(A, Player, FIntPoint(1050, 150));
	if (TestTrue(TEXT("the main pack's window"), MainWindow.IsValid() && MainWindow->GetRowPack(0) != 0))
	{
		const int32 RowPack = MainWindow->GetRowPack(0);
		const bool bHolds = Current().FindPack(RowPack)->Items.Num() > 0;
		BeginPackDrag(RowPack, FVector2D(A.CenterOf(MainWindow->GetRowPlace(0))));
		DropAt(FVector2D(GroundAt));
		TestEqual(TEXT("from the row: the question for a pack with items"), A.Server.Asked.Num(), AskedBefore + (bHolds ? 1 : 0));
		if (bHolds && A.Server.Answer) A.Server.Answer(TEXT("Yes"));
		A.Server.Run();
		TestTrue(TEXT("from the row: dropped"), A.Server.Sent.Num() == 1 && A.Server.Sent[0].Kind == EStepKind::PackGround && Current().FindPack(RowPack) == nullptr);
	}
	return true;
}

// Automation build 3 second changes (gvbz, 2026-12-05): a pack's menu: Examine first, before Protect Pack or Unprotect Pack; a focus has
// Examine alone; the main pack's own icon has none; while a series of moves runs Examine stays. The row opens the pack's examine window.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackWindowPackMenuTest, "ACE.Personal.UI.PackWindow.PackMenu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackWindowPackMenuTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	using namespace PersonalUIBackpack;
	FFixture Fixture(TEXT("PackMenu.json"));
	FActionScene A;
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	A.Server.S.Packs[3].Items.Reset();
	A.Server.S.Packs[3].bFocus = true;
	A.Server.Show();
	A.Scene->Paint();
	const int32 Sack = Current().Packs[1].Guid, Second = Current().Packs[2].Guid, Focus = Current().Packs[3].Guid;
	TestEqual(TEXT("the row's word"), FString(PackExamineRow), FString(TEXT("Examine")));
	TestEqual(TEXT("a pack: Examine, Protect Pack"), PackMenuRows(Sack), TArray<FString>({TEXT("Examine"), TEXT("Protect Pack")}));
	SetPackProtected(Sack, true);
	TestEqual(TEXT("a protected pack: Examine, Unprotect Pack"), PackMenuRows(Sack), TArray<FString>({TEXT("Examine"), TEXT("Unprotect Pack")}));
	TestEqual(TEXT("a focus: Examine alone"), PackMenuRows(Focus), TArray<FString>({TEXT("Examine")}));
	TestFalse(TEXT("the main pack's own icon: no Examine"), PackMenuRows(Player).Contains(TEXT("Examine")));
	TestEqual(TEXT("something that is no pack: no rows"), PackMenuRows(0x7FFFFFF0).Num(), 0);
	// Through the widgets: the column's place of a pack and of a focus.
	A.Scene->Click(A.CenterOf(A.Page->GetPackSlot(2)), EKeys::RightMouseButton);
	TSharedPtr<SPersonalUIMenu> Menu = A.Page->GetMenu();
	TestTrue(TEXT("a right click on a pack of the column: Examine first"), Menu.IsValid() && Menu->GetItems().Num() == 2 && Menu->GetItems()[0].Text == TEXT("Examine")
		&& Menu->GetItems()[1].Text == TEXT("Protect Pack"));
	if (Menu)
	{
		Menu->Pick(0);
	}
	TestEqual(TEXT("Examine: the pack's examine window"), A.Server.Examined, TArray<int32>({Second}));
	TestFalse(TEXT("Examine does not protect it"), IsPackProtected(Second));
	A.Server.Examined.Reset();
	A.Scene->Paint();
	A.Scene->Click(A.CenterOf(A.Page->GetPackSlot(3)), EKeys::RightMouseButton);
	Menu = A.Page->GetMenu();
	TestTrue(TEXT("a right click on a focus: a menu with Examine alone"), Menu.IsValid() && Menu->GetItems().Num() == 1 && Menu->GetItems()[0].Text == TEXT("Examine"));
	if (Menu)
	{
		Menu->Pick(0);
	}
	TestEqual(TEXT("Examine: the focus's examine window"), A.Server.Examined, TArray<int32>({Focus}));
	A.Server.Examined.Reset();
	// While a series of moves runs: Examine stays, the protect row is not offered.
	ItemClicked(A.ItemAt(Player, 0), false, false);
	ItemClicked(A.ItemAt(Player, 1), true, false);
	A.Server.PollsToAnswer = 50;
	A.Drag(A.ItemAt(Player, 0), A.CenterOfSlot(Player, 0), A.CenterOf(A.Page->GetPackSlot(2)));
	if (TestTrue(TEXT("a series of moves runs"), IsBusy()))
	{
		TestEqual(TEXT("during a series: a pack has Examine alone"), PackMenuRows(Second), TArray<FString>({TEXT("Examine")}));
		TestEqual(TEXT("during a series: a focus has Examine"), PackMenuRows(Focus), TArray<FString>({TEXT("Examine")}));
		PickPackMenuRow(Second, TEXT("Examine"));
		TestEqual(TEXT("during a series: Examine works"), A.Server.Examined, TArray<int32>({Second}));
	}
	A.Server.PollsToAnswer = 2;
	A.Server.Run(2000);
	return true;
}

// Automation build 3 second changes, pictures (-RenderOffscreen): a pack's menu and a focus's menu in the packs column, and the question
// window of a pack with items dropped on the ground, at every step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIBackpackAuto3Fix2PicturesTest, "ACE.Personal.UI.Backpack.Auto3Fix2Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIBackpackAuto3Fix2PicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpackTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FFixture Fixture(TEXT("Auto3Fix2Pictures.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetArtForTests(&Art);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetArtForTests(nullptr); PersonalUIScale::SetTestStep(0); };
	const FString Out = PictureDir() / TEXT("Auto3Fix2");
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1200.f, Step), Css(900.f, Step));
		D.Options = FPersonalUIDeskOptions();
		D.SetScreen(Screen, Step);
		FFakeServer Server;
		Server.S = MakeActionInventory();
		Server.OtherWindow = FIntRect();
		// The fourth place of the column: a focus.
		Server.S.Packs[3].Items.Reset();
		Server.S.Packs[3].bFocus = true;
		const FPersonalUIBackpackEnv Env = Server.Env();
		PersonalUIBackpack::SetEnvForTests(&Env);
		Server.Show();
		OpenPacks().SetCharacter(FOpenPacks::Key(Server.S.Server, Server.S.Character));
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		PersonalUIMenu::CloseAll(TEXT("test"));
		const FString Id = PersonalUIMenu::OpenNew(0, INDEX_NONE, FString(), TEXT("test"));
		D.MoveTo(Id, FIntPoint(Css(60.f, Step), Css(40.f, Step)));
		Render(Root, Screen);
		const TSharedRef<SPersonalUIBackpackPage> Page = PersonalUIBackpack::Pages().Last();
		const int32 M = Css(24.f, Step);
		auto MenuShot = [&](const TCHAR* Name, int32 Place, const TArray<FString>& Expected)
		{
			const TSharedPtr<SPersonalUIItemSlot> Slot = Page->GetColumnPlace(Place);
			if (!TestTrue(At + TEXT(": the column's place for ") + Name, Slot.IsValid()))
			{
				return;
			}
			const FIntRect R = RectOf(Slot);
			Page->GetHost()->OpenPackProtectMenu(Current().Packs[Place].Guid, FVector2D(R.Min + R.Size() / 2));
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const TSharedPtr<SPersonalUIMenu> Menu = Page->GetMenu();
			if (!TestTrue(At + TEXT(": the menu opens for ") + Name, Menu.IsValid()))
			{
				return;
			}
			TArray<FString> Rows;
			for (const FPersonalUIMenuItem& Item : Menu->GetItems())
			{
				Rows.Add(Item.Text);
			}
			TestEqual(At + TEXT(": the rows of ") + Name, Rows, Expected);
			const FIntRect MenuRect = RectOf(Menu);
			const FIntRect Column(RectOf(Page->GetColumnPlace(0)).Min, RectOf(Page->GetColumnPlace(4)).Max);
			const FIntRect Area(FIntPoint(FMath::Min(Column.Min.X, MenuRect.Min.X) - M, FMath::Min(Column.Min.Y, MenuRect.Min.Y) - M),
				FIntPoint(FMath::Max(Column.Max.X, MenuRect.Max.X) + M, FMath::Max(Column.Max.Y, MenuRect.Max.Y) + M));
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Crop(Picture, Area));
			Page->CloseTip();
			Render(Root, Screen);
		};
		MenuShot(TEXT("Auto3Fix2_Menu_Pack"), 1, {TEXT("Examine"), TEXT("Protect Pack")});
		MenuShot(TEXT("Auto3Fix2_Menu_Focus"), 3, {TEXT("Examine")});
		PersonalUIMenu::CloseAll(TEXT("test"));
		// The question window, with the pack's name.
		const FPersonalUIConfirmForm Form = PersonalUIBackpack::PackDropForm(TEXT("Loot Sack"));
		const TSharedRef<SPersonalUIConfirm> Question = SNew(SPersonalUIConfirm).Form(Form);
		const TSharedRef<SWidget> QuestionRoot = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SPersonalUIScaler)[Question]];
		Render(QuestionRoot, Screen);
		const FPicture Picture = Render(QuestionRoot, Screen);
		const FIntRect Q = RectOf(Question);
		SavePng(Out / FString::Printf(TEXT("%d/Auto3Fix2_Question_DropPack.png"), Step), Crop(Picture, FIntRect(Q.Min - FIntPoint(M, M), Q.Max + FIntPoint(M, M))));
		const TArray<TSharedPtr<SPersonalUIButton>>& Buttons = Question->GetButtons();
		if (TestEqual(At + TEXT(": the question has two buttons"), Buttons.Num(), 2))
		{
			TestTrue(At + TEXT(": Yes at the left of No"), RectOf(Buttons[0]).Max.X <= RectOf(Buttons[1]).Min.X && Form.ShownButtons() == TArray<FString>({TEXT("Yes"), TEXT("No")}));
		}
		PersonalUIBackpack::SetEnvForTests(nullptr);
	}
	return true;
}

#endif