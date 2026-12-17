#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUILayoutCapture.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Texture2D.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIHudCombat.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUISizes.h"
#include "ACEInputBindings.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"

/**
 * Layout dump (tests only, its own group: PersonalDump.UILayouts, not part of any group run before a merge). For every window of the new
 * interface, in the scenes the picture tests show, at Interface Scale 80, 100 and 120, with gvbz's defaults (his layout, keys and options):
 * the window alone on a clear ground (a PNG, cut to what it draws, shadow included) and every element it draws, read from Slate's draw
 * list while it paints (PersonalUILayoutCapture.h), as JSON. Output: -PersonalLayoutDump=<folder>, else Saved/Automation/LayoutDump.
 * Run: Automation RunTests PersonalDump.UILayouts (offscreen; nothing is drawn with -nullrhi).
 */
namespace PersonalUILayoutDump
{
	FString OutDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalLayoutDump="), Dir) ? Dir : FPaths::ProjectSavedDir() / TEXT("Automation/LayoutDump");
	}

	TArray<int32> Scales()
	{
		FString Text;
		if (FParse::Value(FCommandLine::Get(), TEXT("PersonalLayoutDumpScales="), Text))
		{
			TArray<FString> Parts;
			Text.ParseIntoArray(Parts, TEXT(","));
			TArray<int32> Out;
			for (const FString& P : Parts)
			{
				Out.Add(FCString::Atoi(*P));
			}
			return Out;
		}
		return {80, 100, 120};
	}

	struct FPixels
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
	};

	FPixels Render(const TSharedRef<SWidget>& Content, FIntPoint Size, const FLinearColor& GroundColor, PersonalUILayoutCapture::FCapture* Capture)
	{
		static FSlateColorBrush Brush(FLinearColor::Black);
		Brush = FSlateColorBrush(GroundColor);
		FPixels Out;
		FWidgetRenderer Renderer(true, true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(FVector2D(Size), TF_Bilinear, false);
		const TSharedRef<SWidget> Root = SNew(SDPIScaler).DPIScale(1.f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Brush).Padding(0.f)]
			+ SOverlay::Slot()[Content]
		];
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			if (Pass == 2 && Capture)
			{
				Capture->Start();
			}
			Renderer.DrawWidget(Target, Root, FVector2D(Size), 0.f);
			if (Pass == 2 && Capture)
			{
				Capture->Stop();
			}
		}
		FlushRenderingCommands();
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Out.Pixels);
		Out.W = Size.X;
		Out.H = Size.Y;
		Target->ReleaseResource();
		return Out;
	}

	/** The window on a clear ground: from its pictures over black and over white, each pixel's cover and color. */
	FPixels Matte(const FPixels& Black, const FPixels& White)
	{
		FPixels Out;
		Out.W = Black.W;
		Out.H = Black.H;
		Out.Pixels.SetNumZeroed(Out.W * Out.H);
		for (int32 I = 0; I < Out.Pixels.Num(); ++I)
		{
			const FColor B = Black.Pixels[I], W = White.Pixels[I];
			const float Diff = ((int32(W.R) - B.R) + (int32(W.G) - B.G) + (int32(W.B) - B.B)) / (3.f * 255.f);
			const float A = FMath::Clamp(1.f - Diff, 0.f, 1.f);
			if (A <= 0.5f / 255.f)
			{
				Out.Pixels[I] = FColor(0, 0, 0, 0);
				continue;
			}
			auto Un = [A](uint8 C) { return uint8(FMath::Clamp(FMath::RoundToInt(C / A), 0, 255)); };
			Out.Pixels[I] = FColor(Un(B.R), Un(B.G), Un(B.B), uint8(FMath::Clamp(FMath::RoundToInt(A * 255.f), 0, 255)));
		}
		return Out;
	}

	bool SavePng(const FString& Path, const FPixels& P, const FIntRect& Cut)
	{
		const int32 W = Cut.Width(), H = Cut.Height();
		if (W <= 0 || H <= 0)
		{
			return false;
		}
		TArray<FColor> Part;
		Part.SetNumZeroed(W * H);
		for (int32 Y = 0; Y < H; ++Y)
		{
			for (int32 X = 0; X < W; ++X)
			{
				const int32 SX = Cut.Min.X + X, SY = Cut.Min.Y + Y;
				if (SX >= 0 && SY >= 0 && SX < P.W && SY < P.H)
				{
					Part[Y * W + X] = P.Pixels[SY * P.W + SX];
				}
			}
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(W, H, Part, Png);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveArrayToFile(Png, *Path);
	}

	/** What the dump shares between scenes: the glyph tables and the source's literal strings. */
	struct FShared
	{
		PersonalUILayoutCapture::FGlyphTable Glyphs;
		PersonalUILayoutCapture::FLiterals Literals;
	};

	FShared& Shared()
	{
		static FShared S;
		S.Literals.Read(FPaths::ConvertRelativePathToFull(FPaths::ProjectPluginsDir() / TEXT("ACEClient/Source/ACEClient")));
		return S;
	}

	struct FArtBrush
	{
		TStrongObjectPtr<UTexture2D> Texture;
		FSlateBrush Brush;
		FString What;
	};

	TMap<uint32, TSharedPtr<FArtBrush>>& ArtBrushes()
	{
		static TMap<uint32, TSharedPtr<FArtBrush>> Brushes;
		return Brushes;
	}

	const FSlateBrush* ArtBrush(FColor Color, const TCHAR* What)
	{
		TSharedPtr<FArtBrush>& Found = ArtBrushes().FindOrAdd(Color.DWColor());
		if (!Found)
		{
			Found = MakeShared<FArtBrush>();
			UTexture2D* Texture = UTexture2D::CreateTransient(8, 8, PF_B8G8R8A8);
			FColor* Data = static_cast<FColor*>(Texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
			for (int32 I = 0; I < 64; ++I)
			{
				Data[I] = Color;
			}
			Texture->GetPlatformData()->Mips[0].BulkData.Unlock();
			Texture->SRGB = true;
			Texture->UpdateResource();
			Found->Texture.Reset(Texture);
			Found->Brush.SetResourceObject(Texture);
			Found->Brush.ImageSize = FVector2D(8.0, 8.0);
			Found->Brush.DrawAs = ESlateBrushDrawType::Image;
			Found->What = What;
		}
		return &Found->Brush;
	}

	TFunction<TArray<const SWidget*>()>& NextExtraRoots()
	{
		static TFunction<TArray<const SWidget*>()> Find;
		return Find;
	}

	void SetExtraRoots(TFunction<TArray<const SWidget*>()> Find)
	{
		NextExtraRoots() = MoveTemp(Find);
	}

	/** What a piece of game art is, by the widget that draws it. */
	FString WhatOf(const FString& WidgetType, const FSlateRect& Rect)
	{
		const TPair<const TCHAR*, const TCHAR*> Table[] = {
			{TEXT("Plugin"), TEXT("plugin icon")},
			{TEXT("Barber"), TEXT("game interface picture")},
			{TEXT("Wiki"), TEXT("web page")},
			{TEXT("Browser"), TEXT("web page")},
			{TEXT("Chess"), TEXT("chess piece")},
			{TEXT("SpellIcon"), TEXT("spell icon")},
			{TEXT("Spell"), TEXT("spell icon")},
			{TEXT("Skill"), TEXT("skill icon")},
			{TEXT("Model"), TEXT("character model")},
			{TEXT("Map"), TEXT("map")},
			{TEXT("Compass"), TEXT("map")},
			{TEXT("Slot"), TEXT("item icon")},
			{TEXT("Icon"), TEXT("item icon")},
			{TEXT("Item"), TEXT("item icon")},
		};
		for (const TPair<const TCHAR*, const TCHAR*>& T : Table)
		{
			if (WidgetType.Contains(T.Key))
			{
				return T.Value;
			}
		}
		return TEXT("game art");
	}

	/** Writes one window's state at one scale. Content: what to render; Window: the window's own widget in it. Screen: the render's size. */
	bool Dump(FAutomationTestBase& Test, const FString& Window, const FString& State, int32 Scale, const TSharedRef<SWidget>& Content,
		TFunction<const SWidget*()> FindWindow, FIntPoint Screen, TFunction<void()> Before)
	{
		FShared& S = Shared();
		PersonalUILayoutCapture::FCapture Capture;
		Capture.GlyphTable = &S.Glyphs;
		Capture.Literals = &S.Literals;
		Capture.Scale = Scale;
		Capture.WhatOf = &WhatOf;
		Capture.ArtTints = ArtTints();
		// A slot's line: a rounded outline the client paints in white (tinted), its width and corner by the scale it is drawn at.
		Capture.DrawnOf = [](const FSlateShaderResourceProxy* Proxy, const PersonalUILayoutCapture::FAdded&, const FSlateRect& Rect, FJsonObject& O)
		{
			const int32 Size = FMath::RoundToInt(Rect.GetSize().X);
			if (Size <= 0 || FMath::RoundToInt(Rect.GetSize().Y) != Size)
			{
				return false;
			}
			for (int32 Percent = 80; Percent <= 160; Percent += 10)
			{
				const FSlateBrush* Line = PersonalUIShortcutBarsWidgets::SlotLineBrush(Size, Percent);
				if (Line && Line->GetRenderingResource().GetResourceProxy() == Proxy)
				{
					O.SetStringField(TEXT("kind"), TEXT("drawn"));
					O.SetStringField(TEXT("what"), TEXT("slot line"));
					O.SetNumberField(TEXT("width"), PersonalUIShortcutBarsWidgets::SlotLineWidthPx(Percent));
					O.SetNumberField(TEXT("radius"), PersonalUIShortcutBarsWidgets::SlotLineRadiusPx(Percent));
					return true;
				}
			}
			return false;
		};
		// A drop-down's face: the client keeps its arrow's rows whole in a picture made from the piece for the face's height.
		Capture.Resolve = [](const FSlateShaderResourceProxy* Proxy, const PersonalUILayoutCapture::FAdded& A, PersonalUILayoutCapture::FPieceRef& Out)
		{
			if (!A.WidgetType.ToString().Contains(TEXT("Select")))
			{
				return false;
			}
			const int32 H = FMath::RoundToInt(A.WidgetBox.GetSize().Y);
			for (const TCHAR* Name : {TEXT("drop_ready"), TEXT("drop_hover"), TEXT("drop_held"), TEXT("drop_open"), TEXT("drop_green_ready"),
				TEXT("drop_green_hover"), TEXT("drop_green_held"), TEXT("drop_green_open")})
			{
				const FPersonalUIStyle::FDrawn D = FPersonalUIStyle::Get().DrawnWhole(FName(Name), H);
				if (D.Brush && D.Brush->GetRenderingResource().GetResourceProxy() == Proxy)
				{
					Out = PersonalUILayoutCapture::FPieceRef{FName(Name), FPersonalUIStyle::Get().LoadedStep(), TEXT("sign_whole")};
					return true;
				}
			}
			return false;
		};
		// One paint to lay out and load every piece the window asks for, then the pieces' textures.
		Render(Content, Screen, FLinearColor::Black, nullptr);
		Capture.MapPieces();
		for (const TPair<uint32, TSharedPtr<FArtBrush>>& Art : ArtBrushes())
		{
			if (const FSlateShaderResourceProxy* Proxy = Art.Value->Brush.GetRenderingResource().GetResourceProxy())
			{
				Capture.ArtProxies.Add(Proxy, Art.Value->What);
			}
		}
		Capture.Root = FindWindow ? FindWindow() : nullptr;
		if (NextExtraRoots())
		{
			Capture.ExtraRoots = NextExtraRoots()();
			NextExtraRoots() = nullptr;
		}
		const FString At = FString::Printf(TEXT("%s/%s at %d%%"), *Window, *State, Scale);
		if (!Capture.Root)
		{
			Test.AddError(At + TEXT(": the window's widget was not found"));
			return false;
		}
		if (Before)
		{
			Before();
		}
		const FPixels Black = Render(Content, Screen, FLinearColor::Black, &Capture);
		const FPixels White = Render(Content, Screen, FLinearColor::White, nullptr);
		if (!Capture.bDone || Capture.Written.Num() == 0)
		{
			Test.AddError(At + TEXT(": nothing captured"));
			return false;
		}
		const FPixels Clear = Matte(Black, White);
		// The picture: what the window drew (its elements' bounds), cut to the pixels it covers.
		const FSlateRect B = Capture.DrawnBounds;
		FIntRect Area(FMath::Max(0, FMath::FloorToInt(B.Left)), FMath::Max(0, FMath::FloorToInt(B.Top)), FMath::Min(Screen.X, FMath::CeilToInt(B.Right)), FMath::Min(Screen.Y, FMath::CeilToInt(B.Bottom)));
		FIntRect Tight(Area.Max, Area.Min);
		for (int32 Y = Area.Min.Y; Y < Area.Max.Y; ++Y)
		{
			for (int32 X = Area.Min.X; X < Area.Max.X; ++X)
			{
				if (Clear.Pixels[Y * Clear.W + X].A > 0)
				{
					Tight.Min = FIntPoint(FMath::Min(Tight.Min.X, X), FMath::Min(Tight.Min.Y, Y));
					Tight.Max = FIntPoint(FMath::Max(Tight.Max.X, X + 1), FMath::Max(Tight.Max.Y, Y + 1));
				}
			}
		}
		if (Tight.Width() <= 0)
		{
			Test.AddError(At + TEXT(": nothing drawn"));
			return false;
		}
		const FIntPoint Origin(FMath::RoundToInt(Capture.WindowRect.Left), FMath::RoundToInt(Capture.WindowRect.Top));
		const FString Dir = OutDir() / TEXT("windows") / Window;
		const FString Suffix = Scale == 100 ? FString() : FString::Printf(TEXT("_%d"), Scale);
		SavePng(Dir / FString::Printf(TEXT("%s_%d.png"), *State, Scale), Clear, Tight);

		TSharedRef<FJsonObject> Top = MakeShared<FJsonObject>();
		// Written by hand so each element is one line.
		FString Json = TEXT("{\n");
		auto Line = [](const TSharedRef<FJsonObject>& O)
		{
			FString Text;
			const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
			FJsonSerializer::Serialize(O, W);
			return Text;
		};
		auto Value = [](const TSharedPtr<FJsonValue>& V)
		{
			FString Text;
			const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
			FJsonSerializer::Serialize(V, FString(), W);
			return Text;
		};
		const FSlateRect WR = Capture.WindowRect;
		Json += FString::Printf(TEXT("  \"window\": \"%s\",\n  \"state\": \"%s\",\n  \"scale\": %d,\n"), *Window, *State, Scale);
		Json += FString::Printf(TEXT("  \"size\": [%s, %s],\n"), *Value(PersonalUILayoutCapture::Num(WR.GetSize().X)), *Value(PersonalUILayoutCapture::Num(WR.GetSize().Y)));
		Json += FString::Printf(TEXT("  \"picture\": [%s, %s, %d, %d],\n"), *Value(PersonalUILayoutCapture::Num(Tight.Min.X - WR.Left)), *Value(PersonalUILayoutCapture::Num(Tight.Min.Y - WR.Top)),
			Tight.Width(), Tight.Height());
		Json += TEXT("  \"elements\": [\n");
		for (int32 I = 0; I < Capture.Written.Num(); ++I)
		{
			Json += TEXT("    ") + Line(Capture.Written[I]->AsObject().ToSharedRef()) + (I + 1 < Capture.Written.Num() ? TEXT(",\n") : TEXT("\n"));
		}
		Json += TEXT("  ]\n}\n");
		FFileHelper::SaveStringToFile(Json, *(Dir / FString::Printf(TEXT("%s%s.json"), *State, *Suffix)), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

		for (const FString& P : Capture.Problems)
		{
			Test.AddInfo(At + TEXT(": ") + P);
		}
		for (const TPair<FString, int32>& Art : Capture.UnknownArt)
		{
			Test.AddInfo(FString::Printf(TEXT("%s: game art from %s (%d)"), *At, *Art.Key, Art.Value));
		}
		Test.AddInfo(FString::Printf(TEXT("%s: %d elements, window %.0fx%.0f, picture %dx%d"), *At, Capture.Written.Num(), WR.GetSize().X, WR.GetSize().Y, Tight.Width(), Tight.Height()));
		return true;
	}

	/** A desk window: the desk drawn at the screen's size, the window found by its id. */
	bool DumpDesk(FAutomationTestBase& Test, const FString& Window, const FString& State, int32 Scale, const FString& Id, FIntPoint Screen, TFunction<void()> Before)
	{
		const TSharedRef<SWidget> Content = DeskScene();
		return Dump(Test, Window, State, Scale, Content, [Id]() -> const SWidget*
		{
			const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Id);
			return Frame.Get();
		}, Screen, MoveTemp(Before));
	}

	void Hover(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget)
		{
			return;
		}
		const FGeometry G = Widget->GetPaintSpaceGeometry();
		const FVector2D At = FVector2D(G.GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5)));
		const FPointerEvent Event(0, At, At, TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState());
		Widget->OnMouseEnter(G, Event);
		Widget->OnMouseMove(G, Event);
	}

	bool CanDraw(FAutomationTestBase& Test)
	{
		if (GUsingNullRHI || !FApp::CanEverRender())
		{
			Test.AddInfo(TEXT("No renderer (-nullrhi): nothing dumped."));
			return false;
		}
		return true;
	}

	void Paint(const TSharedRef<SWidget>& Content, FIntPoint Screen)
	{
		Render(Content, Screen, FLinearColor::Black, nullptr);
	}

	TSharedRef<SWidget> DeskScene()
	{
		return SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()];
	}

	TMap<FColor, FString>& ArtTints()
	{
		static TMap<FColor, FString> Tints;
		return Tints;
	}

	FIntPoint SetStep(int32 Scale, FVector2D ScreenCss)
	{
		PersonalUIScale::SetTestStep(Scale);
		FPersonalUIStyle::Get().SyncStep();
		const FIntPoint Screen(PersonalUISizes::CssPx(float(ScreenCss.X), Scale), PersonalUISizes::CssPx(float(ScreenCss.Y), Scale));
		PersonalUIWindows::Desk().SetScreen(Screen, Scale);
		PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
		return Screen;
	}

	bool DumpWidget(FAutomationTestBase& Test, const FString& Window, const FString& State, int32 Scale, const TSharedRef<SWidget>& Widget, int32 MarginPx, bool bScaler)
	{
		Widget->SlatePrepass(1.f);
		const FVector2D Desired = Widget->GetDesiredSize() * (bScaler ? PersonalUIScale::Factor() : 1.f);
		const FIntPoint Screen(FMath::CeilToInt(Desired.X) + 2 * MarginPx, FMath::CeilToInt(Desired.Y) + 2 * MarginPx);
		const TSharedRef<SWidget> Content = bScaler ? StaticCastSharedRef<SWidget>(SNew(SBox).Padding(float(MarginPx)).HAlign(HAlign_Left).VAlign(VAlign_Top)[SNew(SPersonalUIScaler)[Widget]])
			: StaticCastSharedRef<SWidget>(SNew(SBox).Padding(float(MarginPx)).HAlign(HAlign_Left).VAlign(VAlign_Top)[Widget]);
		const SWidget* Own = &Widget.Get();
		return Dump(Test, Window, State, Scale, Content, [Own]() { return Own; }, Screen);
	}

	FFixture::FFixture(const TCHAR* Name)
	{
		PreviousIni = GGameUserSettingsIni;
		const FString Base = FPaths::ProjectSavedDir() / TEXT("Automation/LayoutDump") / Name;
		GGameUserSettingsIni = Base + TEXT(".ini");
		File.NoSave = true;
		GConfig->SetFile(GGameUserSettingsIni, &File);
		IFileManager::Get().Delete(*(Base + TEXT(".hud.json")), false, true, true);
		IFileManager::Get().Delete(*(Base + TEXT(".windows.json")), false, true, true);
		PersonalUIWindows::SetSavePathForTests(Base + TEXT(".windows.json"));
		PersonalUIHud::SetSavePathForTests(Base + TEXT(".hud.json"));
		PersonalUIHud::SetCharacterForTests(TEXT("test/layoutdump"));
		FPersonalUIStyle::SetDataDirForTests(FString());
		PersonalUIDefaultLayout::SetEnabledForTests(true);
		FPersonalNewInterface::SetActive(true);
		ACEInputBindings::Reload();
		PersonalNewInterfaceKeys::ApplyActive(PersonalUIKeybinds::DefaultSet());
		PersonalUIHud::RegisterReplaced();
		PersonalUIHud::RegisterTakeovers();
	}

	FFixture::~FFixture()
	{
		PersonalUIHud::CloseEffects(TEXT("test"));
		PersonalUIWindows::CloseAll();
		PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
		PersonalUIWindows::SetSavePathForTests(FString());
		PersonalUIHud::SetSavePathForTests(FString());
		PersonalUIHud::SetCharacterForTests(FString());
		PersonalUIHud::UnregisterTakeovers();
		PersonalUIHud::UnregisterReplaced();
		PersonalUIKeybinds::ResetForTests();
		PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>());
		FPersonalNewInterface::SetActive(false);
		PersonalUIScale::SetTestStep(0);
		GGameUserSettingsIni = PreviousIni;
		ACEInputBindings::Reload();
	}
}

#endif
