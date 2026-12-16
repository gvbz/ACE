#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "Brushes/SlateColorBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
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
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"
#include "ACECharacterOptions.h"
#include "ACERetailChat.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * Stage E5 run 1: the four Settings pages against the palette's references (Reference/<step>/Settings_*.png with
 * settings_rects.json), each page set to the state its reference shows (README, second delivery). The picture helpers are copies of
 * the Community tests' ones, in this file's own namespace.
 */
namespace PersonalUISettingsPicturesTests
{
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

	struct FRefRect
	{
		double X = 0, Y = 0, W = 0, H = 0;
	};

	FRefRect RectOfArray(const TArray<TSharedPtr<FJsonValue>>& R)
	{
		return R.Num() == 4 ? FRefRect{R[0]->AsNumber(), R[1]->AsNumber(), R[2]->AsNumber(), R[3]->AsNumber()} : FRefRect();
	}

	FRefRect Field(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		const TArray<TSharedPtr<FJsonValue>>* R = nullptr;
		if (!O || !O->TryGetArrayField(Key, R) || R->Num() == 0)
		{
			return FRefRect();
		}
		// A list of rectangles (scroll_boxes, scrollbars): the first.
		return (*R)[0]->Type == EJson::Array ? RectOfArray((*R)[0]->AsArray()) : RectOfArray(*R);
	}

	TArray<TSharedPtr<FJsonObject>> Objects(const TSharedPtr<FJsonObject>& Page, const TCHAR* Key)
	{
		TArray<TSharedPtr<FJsonObject>> Out;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Page && Page->TryGetArrayField(Key, Values))
		{
			for (const TSharedPtr<FJsonValue>& V : *Values)
			{
				if (V->Type == EJson::Object)
				{
					Out.Add(V->AsObject());
				}
			}
		}
		return Out;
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

	FIntRect FromRef(const FRefRect& R, int32 Grow)
	{
		return FIntRect(FMath::FloorToInt(R.X) - Grow, FMath::FloorToInt(R.Y) - Grow, FMath::CeilToInt(R.X + R.W) + Grow, FMath::CeilToInt(R.Y + R.H) + Grow);
	}
}

namespace PersonalUISettingsPicturesTests
{
	TSharedRef<FJsonValue> RectValue(const FIntRect& R)
	{
		return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{MakeShared<FJsonValueNumber>(R.Min.X), MakeShared<FJsonValueNumber>(R.Min.Y),
			MakeShared<FJsonValueNumber>(R.Width()), MakeShared<FJsonValueNumber>(R.Height())});
	}

	FIntRect DrawnRect(const TSharedPtr<SWidget>& W, FIntPoint Origin)
	{
		if (!W)
		{
			return FIntRect();
		}
		const FGeometry& G = W->GetCachedGeometry();
		const FVector2D A = FVector2D(G.GetAbsolutePosition()), S = FVector2D(G.GetAbsoluteSize());
		return FIntRect(FMath::RoundToInt(A.X) - Origin.X, FMath::RoundToInt(A.Y) - Origin.Y, FMath::RoundToInt(A.X + S.X) - Origin.X, FMath::RoundToInt(A.Y + S.Y) - Origin.Y);
	}

	/** A page's pieces as drawn, in settings_rects.json's form (pixels from the picture's top left, the window 48 css px in). */
	TSharedRef<FJsonObject> WriteRects(const SPersonalUISettingsPage& P, const FIntRect& Window, FIntPoint Origin, int32 Step)
	{
		auto Css = [Step](float V) { return PersonalUISizes::CssPx(V, Step); };
		// A piece of the scroll box's content not laid out (out of view): its place in the content, moved as a drawn piece's is.
		FIntPoint ContentDelta = FIntPoint::ZeroValue;
		for (int32 I = 0; I < P.GetHeadings().Num(); ++I)
		{
			const FIntRect* At = P.GetPlaced().Find(TEXT("content:heading ") + P.GetHeadingTexts()[I]);
			const FIntRect Drawn = DrawnRect(P.GetHeadings()[I], Origin);
			if (At && Drawn.Width() > 0)
			{
				ContentDelta = Drawn.Min - At->Min;
				break;
			}
		}
		auto OfNamed = [&](const TSharedPtr<SWidget>& W, const FString& PlacedName)
		{
			const FIntRect R = DrawnRect(W, Origin);
			const FIntRect* At = PlacedName.IsEmpty() ? nullptr : P.GetPlaced().Find(TEXT("content:") + PlacedName);
			return R.Width() > 0 || !At ? R : FIntRect(At->Min + ContentDelta, At->Max + ContentDelta);
		};
		auto Of = [&](const TSharedPtr<SWidget>& W) { return DrawnRect(W, Origin); };
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		auto Rects = [](const TArray<FIntRect>& List)
		{
			TArray<TSharedPtr<FJsonValue>> Out;
			for (const FIntRect& R : List)
			{
				Out.Add(RectValue(R));
			}
			return Out;
		};
		auto Named = [](const FString& TextKey, const FString& Text, const FIntRect& R)
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TextKey, Text);
			E->SetField(TEXT("rect"), RectValue(R));
			return E;
		};
		O->SetField(TEXT("window"), RectValue(Window));
		const TSharedPtr<SPersonalUIScrollBox> Box = P.GetScrollBox();
		O->SetArrayField(TEXT("scroll_boxes"), Rects(Box ? TArray<FIntRect>{Of(Box)} : TArray<FIntRect>()));
		O->SetArrayField(TEXT("scrollbars"), Rects(Box && Box->IsNeeded() ? TArray<FIntRect>{Of(Box->GetBar())} : TArray<FIntRect>()));
		if (Box)
		{
			const FIntRect B = Of(Box);
			O->SetArrayField(TEXT("scroll_content"), Rects({FIntRect(B.Min, FIntPoint(B.Max.X, B.Min.Y + Css(P.GetContentHeightCss())))}));
		}
		TArray<TSharedPtr<FJsonValue>> Headings, Buttons, Checks, Sliders, Selects, Inputs;
		for (int32 I = 0; I < P.GetHeadings().Num(); ++I)
		{
			Headings.Add(MakeShared<FJsonValueObject>(Named(TEXT("text"), P.GetHeadingTexts()[I], OfNamed(P.GetHeadings()[I], TEXT("heading ") + P.GetHeadingTexts()[I]))));
		}
		for (const FString& Label : P.GetButtonLabels())
		{
			FString Text = Label;
			Text.RemoveFromEnd(TEXT(" (Screenshots)"));
			Buttons.Add(MakeShared<FJsonValueObject>(Named(TEXT("text"), Text, OfNamed(P.GetButton(Label), TEXT("button ") + Label))));
		}
		for (const FString& Key : P.GetCheckKeys())
		{
			const TSharedPtr<SPersonalUICheck> W = P.GetCheck(Key);
			const bool bToggle = W && W->GetKind() == EPersonalUICheckKind::Toggle;
			const FIntRect R = OfNamed(W, (bToggle ? TEXT("toggle ") : TEXT("check ")) + Key);
			const int32 BoxW = bToggle ? Css(40.f) : Css(20.f), BoxH = bToggle ? Css(22.f) : Css(20.f);
			const TSharedRef<FJsonObject> E = Named(TEXT("text"), Key, R);
			E->SetField(TEXT("box"), RectValue(FIntRect(FIntPoint(R.Min.X, R.Min.Y + (R.Height() - BoxH) / 2), FIntPoint(R.Min.X + BoxW, R.Min.Y + (R.Height() - BoxH) / 2 + BoxH))));
			E->SetBoolField(TEXT("checked"), W && W->IsChecked());
			E->SetBoolField(TEXT("disabled"), W && !W->IsEnabled());
			E->SetBoolField(TEXT("toggle"), bToggle);
			Checks.Add(MakeShared<FJsonValueObject>(E));
		}
		for (const TPair<FString, FIntRect>& Placed : P.GetPlaced())
		{
			FString Label = Placed.Key;
			if (Label.RemoveFromStart(TEXT("content:slider track ")) || Label.RemoveFromStart(TEXT("slider track ")))
			{
				const TSharedPtr<SPersonalUISlider> W = P.GetSlider(Label);
				const FIntRect T = OfNamed(W, TEXT("slider track ") + Label);
				const FIntRect Row(T.Min.X, T.Min.Y - Css(25.f), T.Max.X, T.Max.Y);
				const TSharedRef<FJsonObject> E = Named(TEXT("label"), Label, Row);
				E->SetStringField(TEXT("value"), P.GetSliderValueText(Label));
				E->SetField(TEXT("label_rect"), RectValue(FIntRect(Row.Min, FIntPoint(Row.Max.X, Row.Min.Y + Css(21.f)))));
				E->SetField(TEXT("value_rect"), RectValue(FIntRect(Row.Min, FIntPoint(Row.Max.X, Row.Min.Y + Css(21.f)))));
				E->SetField(TEXT("track"), RectValue(T));
				Sliders.Add(MakeShared<FJsonValueObject>(E));
			}
			else if ((Label.RemoveFromStart(TEXT("content:select ")) || Label.RemoveFromStart(TEXT("select "))) && !Label.StartsWith(TEXT("label ")))
			{
				const TSharedPtr<SPersonalUISelect> W = P.GetSelect(Label);
				const FIntRect R = OfNamed(W, TEXT("select ") + Label);
				const FIntRect Face = W && DrawnRect(W->GetFace(), Origin).Width() > 0 ? Of(W->GetFace()) : R;
				const TSharedRef<FJsonObject> E = Named(TEXT("label"), Label, R);
				E->SetStringField(TEXT("value"), W ? W->GetSelectedText() : FString());
				E->SetField(TEXT("label_rect"), RectValue(R));
				E->SetField(TEXT("box"), RectValue(Face));
				Selects.Add(MakeShared<FJsonValueObject>(E));
			}
		}
		for (const TCHAR* Key : {TEXT("LegionsDatPath"), TEXT("ScreenshotDirectory"), SPersonalUISettingsPage::WikiAddressField})
		{
			if (const TSharedPtr<SPersonalUITextInput> F = P.GetField(Key))
			{
				const FString FieldName = FString(Key) == TEXT("LegionsDatPath") ? TEXT("field AC2 Folder or portal.dat")
					: FString(Key) == TEXT("ScreenshotDirectory") ? TEXT("field Save Screenshots To") : TEXT("field Wiki Address");
				const TSharedRef<FJsonObject> E = Named(TEXT("label"), Key, OfNamed(F, FieldName));
				E->SetStringField(TEXT("value"), F->GetText().ToString());
				Inputs.Add(MakeShared<FJsonValueObject>(E));
			}
		}
		O->SetArrayField(TEXT("headings"), Headings);
		O->SetArrayField(TEXT("buttons"), Buttons);
		O->SetArrayField(TEXT("checks"), Checks);
		O->SetArrayField(TEXT("sliders"), Sliders);
		O->SetArrayField(TEXT("selects"), Selects);
		O->SetArrayField(TEXT("inputs"), Inputs);
		O->SetArrayField(TEXT("other_text"), {});
		if (P.GetPage() == EPersonalUISettingsPage::Chat)
		{
			// The rows under the head: a channel, a filter heading or a filter, each with its name's cell (its text as shown) and its boxes.
			TArray<TSharedPtr<FJsonValue>> Rows;
			const TSharedPtr<SPersonalUICheck> Anchor = P.GetCheck(TEXT("1:1"));
			const FIntRect* AnchorAt = P.GetPlaced().Find(TEXT("content:check 1:1"));
			const FIntPoint Delta = Anchor && AnchorAt ? Of(Anchor).Min - AnchorAt->Min : FIntPoint::ZeroValue;
			TArray<TPair<int32, TSharedRef<FJsonObject>>> Sorted;
			for (const TPair<FString, FIntRect>& Placed : P.GetPlaced())
			{
				FString Name = Placed.Key;
				if (!Name.RemoveFromStart(TEXT("content:")) || !(Name.StartsWith(TEXT("row ")) || Name.StartsWith(TEXT("filter row ")) || Name.StartsWith(TEXT("heading row "))))
				{
					continue;
				}
				const FIntRect Cell(Placed.Value.Min + Delta, Placed.Value.Max + Delta);
				const FIntRect Row(Box ? Of(Box).Min.X : Cell.Min.X, Cell.Min.Y, Box ? Of(Box).Max.X : Cell.Max.X, Cell.Max.Y);
				const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
				E->SetField(TEXT("rect"), RectValue(Row));
				E->SetBoolField(TEXT("selected"), false);
				E->SetArrayField(TEXT("cells"), {MakeShared<FJsonValueObject>(Named(TEXT("text"), P.GetRowText(Name), Cell))});
				Sorted.Add({Row.Min.Y, E});
			}
			Sorted.Sort([](const TPair<int32, TSharedRef<FJsonObject>>& A, const TPair<int32, TSharedRef<FJsonObject>>& B) { return A.Key < B.Key; });
			for (const TPair<int32, TSharedRef<FJsonObject>>& Each : Sorted)
			{
				Rows.Add(MakeShared<FJsonValueObject>(Each.Value));
			}
			O->SetArrayField(TEXT("table_all_rows"), Rows);
			O->SetArrayField(TEXT("table_rows"), Rows);
		}
		return O;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsPicturesTest, "ACE.Personal.UI.Settings.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsPicturesTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	TSharedPtr<FJsonObject> Rects;
	{
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/settings_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/settings_rects.json) are not on this computer: nothing to compare."));
			return true;
		}
	}
	// A settings file of its own, the client's values as the references show them.
	const FString PreviousIni = GGameUserSettingsIni;
	FConfigFile File;
	File.NoSave = true;
	GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUISettingsPictures.ini");
	GConfig->SetFile(GGameUserSettingsIni, &File);
	uint32 O1 = ACECharacterOptions::Options1Default, O2 = ACECharacterOptions::Options2Default;
	PersonalUISettings::FEnv Env;
	Env.Options1 = [&O1] { return O1; };
	Env.Options2 = [&O2] { return O2; };
	Env.ChatFilter = [](int32 W) { return W == 0 ? ACERetailChat::MainWindowDefault : ACERetailChat::FloatyDefaults[FMath::Clamp(W - 1, 0, 3)]; };
	Env.ChatOpacity = [] { return FVector2D(.5f, 1.f); };
	PersonalUISettings::SetEnvForTests(&Env);
	PersonalUISettingsConfig::FEnv ConfigEnv;
	const TMap<FString, float> Engine = {{TEXT("Display"), 1.f}, {TEXT("VSync"), 0.f}, {TEXT("GraphicsQuality"), 2.f}, {TEXT("TextureQuality"), 2.f},
		{TEXT("ViewDistanceQuality"), 2.f}, {TEXT("ShadowQuality"), 2.f}, {TEXT("VisualEffectQuality"), 2.f}, {TEXT("PostProcessingQuality"), 2.f},
		{TEXT("AntiAliasingQuality"), 2.f}, {TEXT("FoliageQuality"), 2.f}, {TEXT("ShadingQuality"), 2.f}};
	ConfigEnv.EngineValue = [&Engine](const FString& K) { return Engine.FindRef(K); };
	ConfigEnv.EngineText = [](const FString& K) { return K == TEXT("Resolution") ? FString(TEXT("3440 × 1440")) : FString(TEXT("Unlimited")); };
	PersonalUISettingsConfig::SetEnvForTests(&ConfigEnv);
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUISettingsPictures.windows.json"));
	PersonalUIControls::SetListInPlaceForTests(true);
	FPersonalUIStyle::SetDataDirForTests(FString());
	ON_SCOPE_EXIT
	{
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::CloseAll();
		PersonalUIWindows::SetSavePathForTests(FString());
		PersonalUIControls::SetListInPlaceForTests(false);
		PersonalUISettings::SetEnvForTests(nullptr);
		PersonalUISettingsConfig::SetEnvForTests(nullptr);
		PersonalUIScale::SetTestStep(0);
		PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
		PersonalUIKeybinds::SelectCommand(FKey());
		GGameUserSettingsIni = PreviousIni;
	};
	const FString Out = PictureDir() / TEXT("Settings");
	// -PersonalUIWriteSettingsRects: the rectangles of Game Play, Config and Chat as this build places them, at the made steps, in
	// settings_rects.json's form (Settings/settings_rects_client.json), for the reference's rect file when a page's layout changes.
	const bool bWriteRects = FParse::Param(FCommandLine::Get(), TEXT("PersonalUIWriteSettingsRects"));
	const TSharedRef<FJsonObject> Written = MakeShared<FJsonObject>();
	TArray<FString> Summary = {TEXT("Picture | step | worst rect (px, piece) | pixels outside the text: mean, share > 24 | sizes")};
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Settings"));
	struct FShot
	{
		const TCHAR* Name;
		EPersonalUISettingsPage Page;
	};
	const FShot Shots[] = {{TEXT("Settings_GamePlay"), EPersonalUISettingsPage::GamePlay}, {TEXT("Settings_Character"), EPersonalUISettingsPage::Character},
		{TEXT("Settings_Chat"), EPersonalUISettingsPage::Chat}, {TEXT("Settings_Config"), EPersonalUISettingsPage::Config},
		{TEXT("Settings_Keybinds"), EPersonalUISettingsPage::Keybinds}};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		if (!Rects->TryGetObjectField(PersonalUIWholePicture::RectsKey(Step), StepObject))
		{
			continue;
		}
		auto Css = [Step](float V) { return PersonalUISizes::CssPx(V, Step); };
		const FIntPoint Screen(Css(1200.f), Css(1000.f));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		const int32 M = Css(48.f);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		for (const FShot& Shot : Shots)
		{
			const TSharedPtr<FJsonObject>* PageRefPtr = nullptr;
			if (!(*StepObject)->TryGetObjectField(Shot.Name, PageRefPtr))
			{
				AddInfo(At + TEXT(": no reference for ") + Shot.Name);
				continue;
			}
			const TSharedPtr<FJsonObject>& Ref = *PageRefPtr;
			// The state of the reference: Character's checks as drawn; the others at their defaults.
			if (Shot.Page == EPersonalUISettingsPage::Character)
			{
				for (const TSharedPtr<FJsonObject>& C : Objects(Ref, TEXT("checks")))
				{
					const FString Text = C->GetStringField(TEXT("text"));
					const PersonalUISettings::FCharacterRow* Row = PersonalUISettings::CharacterRows().FindByPredicate([&Text](const PersonalUISettings::FCharacterRow& R) { return R.Label == Text; });
					const FACECharacterOptionDesc* Desc = Row ? ACECharacterOptions::Find(Row->Option) : nullptr;
					if (Desc)
					{
						uint32& Word = Desc->bInOptions2 ? O2 : O1;
						Word = C->GetBoolField(TEXT("checked")) ? (Word | Desc->Flag) : (Word & ~Desc->Flag);
					}
				}
			}
			PersonalUISettings::ResetForTests();
			PersonalUISettingsConfig::ResetForTests();
			PersonalUIMenu::CloseAll(TEXT("test"));
			for (int32 N = 1; N <= 4; ++N)
			{
				PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
			}
			const FString Id = PersonalUIMenu::OpenNew(Section, int32(Shot.Page), FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(Css(100.f), Css(150.f)));
			if (Shot.Page == EPersonalUISettingsPage::Keybinds)
			{
				// Run 2: the reference's state: Main Menu with the default set's keys (B and F12, F3, F5, F8, F10) and its example file name.
				PersonalUIKeybinds::SetDraftForTests(PersonalUIKeybinds::DefaultSet());
				const TArray<TSharedPtr<FJsonObject>> Names = Objects(Ref, TEXT("other_text"));
				PersonalUIKeybinds::SetFileNameForTests(Names.Num() ? Names[0]->GetStringField(TEXT("text")) : FString());
				// Stage F side item 4: the reference is baked with Community's row selected (its cell was clicked).
				const PersonalUIKeybinds::FCommand* Community = PersonalUIKeybinds::Commands().FindByPredicate([](const PersonalUIKeybinds::FCommand& C) { return C.Label == TEXT("Community"); });
				PersonalUIKeybinds::SelectCommand(Community ? Community->Key : FKey());
				for (const TSharedRef<SPersonalUISettingsPage>& Each : PersonalUISettings::Pages())
				{
					if (Each->GetWindowId() == Id)
					{
						Each->RebuildNow();
					}
				}
			}
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const FIntRect WindowRect = D.Rect(Id);
			const FIntPoint Origin = WindowRect.Min - FIntPoint(M, M);
			const FPicture Client = Crop(Picture, FIntRect(Origin, WindowRect.Max + FIntPoint(M, M)));
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Shot.Name);
			SavePng(Base + TEXT(".png"), Client);
			if (bWriteRects && !PersonalUIWholePicture::At(Step) && (Shot.Page == EPersonalUISettingsPage::GamePlay || Shot.Page == EPersonalUISettingsPage::Config
				|| Shot.Page == EPersonalUISettingsPage::Chat))
			{
				for (const TSharedRef<SPersonalUISettingsPage>& Each : PersonalUISettings::Pages())
				{
					if (Each->GetWindowId() == Id && Each->GetPage() == Shot.Page)
					{
						TSharedPtr<FJsonObject> StepOut;
						const FString Key = FString::FromInt(Step);
						if (!Written->HasField(Key))
						{
							Written->SetObjectField(Key, MakeShared<FJsonObject>());
						}
						Written->GetObjectField(Key)->SetObjectField(Shot.Name, PersonalUISettingsPicturesTests::WriteRects(*Each, FIntRect(WindowRect.Min - Origin, WindowRect.Max - Origin), Origin, Step));
					}
				}
			}
			if (Shot.Page == EPersonalUISettingsPage::Chat)
			{
				// The filter rows under the channels, the head in place, the box columns moved left by the bar. The palette's
				// rectangles show the table before it; the page is compared whole with its picture at every step, at the top of the list
				// and scrolled to its last row (Settings_Chat_Scrolled).
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Base);
				for (const TSharedRef<SPersonalUISettingsPage>& Each : PersonalUISettings::Pages())
				{
					if (Each->GetWindowId() == Id && Each->GetScrollBox())
					{
						Each->GetScrollBox()->SetOffsetPx(Each->GetScrollBox()->MaxOffsetPx());
					}
				}
				Render(Root, Screen);
				const FPicture Scrolled = Crop(Render(Root, Screen), FIntRect(Origin, WindowRect.Max + FIntPoint(M, M)));
				const FString ScrolledBase = Out / FString::Printf(TEXT("%d/Settings_Chat_Scrolled"), Step);
				SavePng(ScrolledBase + TEXT(".png"), Scrolled);
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, TEXT("Settings_Chat_Scrolled"), Scrolled, ScrolledBase);
				continue;
			}
			if (PersonalUIWholePicture::Compared(Step))
			{
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Base);
			}
			if (PersonalUIWholePicture::At(Step))
			{
				// Interface Scale fixes: no palette rectangles at this step.
				continue;
			}
			FPicture Reference;
			if (!LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Shot.Name), Reference))
			{
				AddInfo(At + TEXT(": no picture for ") + Shot.Name);
				continue;
			}
			SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
			TSharedPtr<SPersonalUISettingsPage> P;
			for (const TSharedRef<SPersonalUISettingsPage>& Each : PersonalUISettings::Pages())
			{
				if (Each->GetWindowId() == Id && Each->GetPage() == Shot.Page)
				{
					P = Each;
				}
			}
			if (!TestTrue(At + TEXT(": the page ") + Shot.Name, P.IsValid()))
			{
				continue;
			}
			auto Of = [&](const TSharedPtr<SWidget>& W) { const FIntRect R = RectOf(W); return FIntRect(R.Min - Origin, R.Max - Origin); };
			double Worst = 0.0;
			FString WorstPiece;
			auto Check = [&](const FString& Piece, const FIntRect& C, const FRefRect& R, double Within = 2.0)
			{
				const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - R.X), FMath::Abs(C.Min.Y - R.Y)), FMath::Max(FMath::Abs(C.Width() - R.W), FMath::Abs(C.Height() - R.H)));
				if (Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Piece;
				}
				const FString Text = FString::Printf(TEXT("%s: %s %s within %.0f px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, Shot.Name, *Piece, Within,
					C.Min.X, C.Min.Y, C.Width(), C.Height(), R.X, R.Y, R.W, R.H);
				TestTrue(Text, Largest <= Within);
			};
			// Text areas, left out of the pixels (another font engine), in both pictures.
			TArray<FIntRect> Skip;
			auto SkipRef = [&](const FRefRect& R, int32 Grow) { if (R.W > 0 && R.H > 0) Skip.Add(FromRef(R, Grow)); };
			auto SkipWidget = [&](const TSharedPtr<SWidget>& W, int32 Grow) { if (W) { const FIntRect R = Of(W); Skip.Add(FIntRect(R.Min - FIntPoint(Grow, Grow), R.Max + FIntPoint(Grow, Grow))); } };
			Check(TEXT("window"), FIntRect(WindowRect.Min - Origin, WindowRect.Max - Origin), Field(Ref, TEXT("window")));
			const FRefRect Box = Field(Ref, TEXT("scroll_boxes"));
			const bool bScroll = Box.W > 0.0;
			auto InView = [&](const FRefRect& R) { return !bScroll || (R.Y >= Box.Y && R.Y + R.H <= Box.Y + Box.H); };
			// The section and page tab rows (the window's own chrome; their labels are text, the MenuWindow tests compare them).
			// Settings fixes: the Chat reference's right column now ends on the content's edge (third delivery), so every page's
			// pieces are compared where they are, nothing moved or left out.
			Skip.Add(FIntRect(0, 0, Client.W, Css(130.f)));
			for (const TSharedPtr<FJsonObject>& H : Objects(Ref, TEXT("headings")))
			{
				const FString Text = H->GetStringField(TEXT("text"));
				if (!InView(Field(H, TEXT("rect"))))
				{
					continue;
				}
				const int32 I = P->GetHeadingTexts().IndexOfByKey(Text);
				if (TestTrue(At + TEXT(": the heading ") + Text, P->GetHeadings().IsValidIndex(I)))
				{
					const FIntRect C = Of(P->GetHeadings()[I]);
					const FRefRect R = Field(H, TEXT("rect"));
					Check(TEXT("heading ") + Text, C, R);
					const int32 TextW = Css(24.f) + PersonalUIFonts::WidthPx(Text, PersonalUIFonts::Section(), Step) + 6;
					Skip.Add(FIntRect(C.Min - FIntPoint(2, 3), FIntPoint(C.Min.X + TextW, C.Max.Y + 3)));
					Skip.Add(FIntRect(FMath::FloorToInt(R.X) - 2, FMath::FloorToInt(R.Y) - 3, FMath::CeilToInt(R.X) + TextW, FMath::CeilToInt(R.Y + R.H) + 3));
				}
			}
			bool bGamePlayUp = false;
			for (const TSharedPtr<FJsonObject>& B : Objects(Ref, TEXT("buttons")))
			{
				FString Text = B->GetStringField(TEXT("text"));
				if (Shot.Page == EPersonalUISettingsPage::Config && Text == TEXT("Browse...") && Field(B, TEXT("rect")).Y > Css(1000.f))
				{
					Text += TEXT(" (Screenshots)");
				}
				const TSharedPtr<SPersonalUIButton> W = P->GetButton(Text);
				FRefRect R = Field(B, TEXT("rect"));
				if (Text == TEXT("Apply") || Text == TEXT("Reset"))
				{
					// UI fixes (gvbz, 2026-12-08): the pages have no Apply and no Reset any more; the references' two buttons are left out.
					TestFalse(At + TEXT(": UI fixes: no button ") + Text, W.IsValid());
					Skip.Add(FromRef(R, 1));
					continue;
				}
				if (Shot.Page == EPersonalUISettingsPage::Keybinds && !W.IsValid())
				{
					continue; // a key cell: below, by its row
				}
				if (Shot.Page == EPersonalUISettingsPage::GamePlay)
				{
					// Package check (gvbz, 2026-12-12): Keyboard Layout is gone; the buttons under it are one place (42 css px) higher.
					if (Text == TEXT("Keyboard Layout"))
					{
						TestFalse(At + TEXT(": no button ") + Text, W.IsValid());
						bGamePlayUp = true;
						continue;
					}
					R.Y -= bGamePlayUp ? Css(42.f) : 0;
				}
				if (R.Y + R.H > Field(Ref, TEXT("window")).Y + Field(Ref, TEXT("window")).H)
				{
					continue; // scrolled out of view in the reference
				}
				if (TestTrue(At + TEXT(": the button ") + Text, W.IsValid()))
				{
					Check(TEXT("button ") + Text, Of(W), R);
					Skip.Add(FromRef(FRefRect{R.X + Css(6.f), R.Y + Css(6.f), R.W - Css(12.f), R.H - Css(12.f)}, 0));
					SkipWidget(W, -Css(6.f));
				}
			}
			if (bScroll && P->GetScrollBox())
			{
				Check(TEXT("scroll box"), Of(P->GetScrollBox()), Box);
				if (P->GetScrollBox()->IsNeeded())
				{
					// The scrollbar's handle is drawn by the bake at the card's proportion; left out of the pixels.
					SkipWidget(P->GetScrollBox()->GetBar(), 1);
					SkipRef(Field(Ref, TEXT("scrollbars")), 1);
				}
			}
			if (Shot.Page == EPersonalUISettingsPage::Keybinds)
			{
				// Run 2: the groups (their text left out) and the key cells of the rows in view (their text left out).
				const TArray<TSharedPtr<FJsonObject>> Groups = Objects(Ref, TEXT("groups"));
				for (int32 G = 0; G < Groups.Num(); ++G)
				{
					const FRefRect R = Field(Groups[G], TEXT("rect"));
					const FString Name = Groups[G]->GetStringField(TEXT("text"));
					if (TestTrue(At + TEXT(": the group ") + Name, P->GetGroupRows().IsValidIndex(G)))
					{
						Check(TEXT("group ") + Name, Of(P->GetGroupRows()[G]), R);
						TestEqual(At + TEXT(": group ") + Name + TEXT(" selected as the reference"), P->GetGroupRows()[G]->IsSelected(), Groups[G]->GetBoolField(TEXT("selected")));
						const FIntRect C = Of(P->GetGroupRows()[G]);
						Skip.Add(FIntRect(C.Min + FIntPoint(Css(8.f), Css(4.f)), C.Max - FIntPoint(Css(8.f), Css(4.f))));
					}
					Skip.Add(FromRef(FRefRect{R.X + Css(8.f), R.Y + Css(4.f), R.W - Css(16.f), R.H - Css(8.f)}, 0));
				}
				// The Shortcut Bars (2026-11-29): a seventh group, Shortcut Bars, under the six the reference was baked with (stage F): its
				// row left out of the pixels.
				for (int32 G = Groups.Num(); G < P->GetGroupRows().Num(); ++G)
				{
					Skip.Add(Of(P->GetGroupRows()[G]));
				}
				// HUD sizes side item (2026-11-29): the group list is a list box (Settings_Keybinds.png: the black ground, the thin line and the
				// dark edge outside it, around the whole list). The pixels above passed without it: its two lines are 1 css px each around 190 by
				// 224 (about 830 of the picture's 777,000 pixels at 100%, under the share's 1% and the mean's 1.5), and the rect file lists the
				// rows, not the box, so no rect covered it. Checked here: its rect is the rows' outline, and across each of its four sides the
				// pixels from 3 outside to 2 inside (averaged along the side) are the reference's.
				if (P->GetGroupRows().Num() == Groups.Num() && Groups.Num() > 0)
				{
					const FRefRect R0 = Field(Groups[0], TEXT("rect")), RN = Field(Groups.Last(), TEXT("rect"));
					const FRefRect RefList{R0.X, R0.Y, RN.X + RN.W - R0.X, RN.Y + RN.H - R0.Y};
					const TSharedPtr<SWidget> ListBox = P->GetGroupListBox();
					if (TestTrue(At + TEXT(": the group list's box"), ListBox.IsValid()))
					{
						Check(TEXT("group list box"), Of(ListBox), RefList, 1.0);
					}
					const FIntRect C = ListBox ? Of(ListBox) : FIntRect();
					// At 80 and 120 the reference is the client's own picture: the box at the same place.
					const FIntRect RL = PersonalUIWholePicture::Compared(Step) ? C
						: FIntRect(FMath::RoundToInt(RefList.X), FMath::RoundToInt(RefList.Y), FMath::RoundToInt(RefList.X + RefList.W), FMath::RoundToInt(RefList.Y + RefList.H));
					int32 WorstLine = 0;
					FString Profile;
					for (int32 Side = 0; Side < 4 && C.Width() > 0; ++Side)
					{
						// Side 0 left, 1 right, 2 top, 3 bottom; Away is the pixel from the box's edge (0 the first inside, -1 the first outside).
						for (int32 Away = -3; Away <= 2; ++Away)
						{
							auto Average = [&](const FPicture& Pic, const FIntRect& R)
							{
								int64 Sum[3] = {0, 0, 0};
								int32 N = 0;
								const bool bVertical = Side < 2;
								const int32 From = bVertical ? R.Min.Y + Css(6.f) : R.Min.X + Css(6.f);
								const int32 To = bVertical ? R.Max.Y - Css(6.f) : R.Max.X - Css(6.f);
								for (int32 T = From; T < To; ++T)
								{
									const int32 X = Side == 0 ? R.Min.X + Away : Side == 1 ? R.Max.X - 1 - Away : T;
									const int32 Y = Side == 2 ? R.Min.Y + Away : Side == 3 ? R.Max.Y - 1 - Away : T;
									const FColor Px = Pic.At(X, Y);
									Sum[0] += Px.R;
									Sum[1] += Px.G;
									Sum[2] += Px.B;
									++N;
								}
								return FIntVector(int32(Sum[0] / FMath::Max(1, N)), int32(Sum[1] / FMath::Max(1, N)), int32(Sum[2] / FMath::Max(1, N)));
							};
							const FIntVector A = Average(Client, C), B = Average(Reference, RL);
							const int32 Diff = FMath::Max3(FMath::Abs(A.X - B.X), FMath::Abs(A.Y - B.Y), FMath::Abs(A.Z - B.Z));
							WorstLine = FMath::Max(WorstLine, Diff);
							if (Away == -1 || Away == -2)
							{
								Profile += FString::Printf(TEXT(" %s%d %d,%d,%d (reference %d,%d,%d);"), Side == 0 ? TEXT("left") : Side == 1 ? TEXT("right") : Side == 2 ? TEXT("top") : TEXT("bottom"),
									Away, A.X, A.Y, A.Z, B.X, B.Y, B.Z);
							}
						}
					}
					const FString Text = FString::Printf(TEXT("%s: Settings_Keybinds: the group list's line and dark edge on all four sides as the reference's (largest difference %d;%s)"),
						*At, WorstLine, *Profile);
					TestTrue(Text, C.Width() > 0 && WorstLine <= 24);
					AddInfo(Text);
				}
				for (const TSharedPtr<FJsonObject>& K : Objects(Ref, TEXT("keys")))
				{
					const FString Label = K->GetStringField(TEXT("command"));
					const PersonalUIKeybinds::FCommand* Cmd = PersonalUIKeybinds::Commands().FindByPredicate([&Label](const PersonalUIKeybinds::FCommand& C) { return C.Label == Label; });
					const TArray<TSharedPtr<FJsonObject>> Cells = Objects(K, TEXT("cells"));
					TestTrue(At + TEXT(": the command ") + Label, Cmd != nullptr);
					for (int32 C = 0; C < Cells.Num() && C < 3; ++C)
					{
						const FRefRect R = Field(Cells[C], TEXT("rect"));
						if (!InView(R))
						{
							continue;
						}
						const TSharedPtr<SPersonalUIKeyCell> Cell = Cmd ? P->GetKeyCell(Cmd->Key, PersonalUIKeybinds::ShownSlots[C]) : nullptr;
						if (TestTrue(At + TEXT(": the cell ") + Label, Cell.IsValid()))
						{
							Check(FString::Printf(TEXT("cell %s %d"), *Label, C + 1), Of(Cell), R, 1.0);
							TestEqual(At + TEXT(": ") + Label + TEXT(" shows"), Cell->GetCellText(), Cells[C]->GetStringField(TEXT("text")));
							SkipWidget(Cell, -Css(4.f));
						}
						Skip.Add(FromRef(FRefRect{R.X + Css(4.f), R.Y + Css(4.f), R.W - Css(8.f), R.H - Css(8.f)}, 0));
					}
				}
			}
			// Check boxes and toggles: the control's box (the label's width is the font engine's).
			const TArray<TSharedPtr<FJsonObject>> Checks = Objects(Ref, TEXT("checks"));
			for (int32 I = 0; I < Checks.Num(); ++I)
			{
				const TSharedPtr<FJsonObject>& C = Checks[I];
				FString Key = C->GetStringField(TEXT("text"));
				if (Shot.Page == EPersonalUISettingsPage::Chat && Key.IsEmpty())
				{
					// Row-major: Gameplay has windows 1 to 4; every other row the main window and 1 to 4.
					const int32 G = I < 4 ? 0 : 1 + (I - 4) / 5;
					const int32 Wnd = I < 4 ? I + 1 : (I - 4) % 5;
					Key = FString::Printf(TEXT("%d:%d"), Wnd, G);
				}
				const FRefRect RB = Field(C, TEXT("box"));
				const FRefRect RR = Field(C, TEXT("rect"));
				// The label (text), also of a row only partly in view.
				Skip.Add(FIntRect(FMath::CeilToInt(RB.X + RB.W) + 1, FMath::FloorToInt(RR.Y) - 3, FMath::CeilToInt(RR.X + RR.W) + 6, FMath::CeilToInt(RR.Y + RR.H) + 3));
				if (const TSharedPtr<SPersonalUICheck> Any = P->GetCheck(Key))
				{
					const FIntRect AR = Of(Any);
					Skip.Add(FIntRect(AR.Min.X + Css(20.f) + 1, AR.Min.Y - 3, AR.Max.X + 6, AR.Max.Y + 3));
				}
				if (!InView(RR))
				{
					continue;
				}
				const TSharedPtr<SPersonalUICheck> W = P->GetCheck(Key);
				if (TestTrue(At + TEXT(": the check box ") + Key, W.IsValid()))
				{
					const FIntRect R = Of(W);
					const bool bToggle = C->GetBoolField(TEXT("toggle"));
					const int32 BoxW = bToggle ? Css(40.f) : Css(20.f), BoxH = bToggle ? Css(22.f) : Css(20.f);
					const FIntRect ClientBox(FIntPoint(R.Min.X, R.Min.Y + (R.Height() - BoxH) / 2), FIntPoint(R.Min.X + BoxW, R.Min.Y + (R.Height() - BoxH) / 2 + BoxH));
					Check(TEXT("check box ") + Key, ClientBox, RB, 1.0);
					TestEqual(At + TEXT(": ") + Shot.Name + TEXT(": ") + Key + TEXT(" checked as the reference"), W->IsChecked(), C->GetBoolField(TEXT("checked")));
					// The label: from the box's right end to the row's.
					Skip.Add(FIntRect(ClientBox.Max.X + 1, R.Min.Y - 3, FMath::Max(R.Max.X, FMath::CeilToInt(RR.X + RR.W)) + 6, R.Max.Y + 3));
					Skip.Add(FIntRect(FMath::CeilToInt(RB.X + RB.W) + 1, FMath::FloorToInt(RR.Y) - 3, FMath::CeilToInt(RR.X + RR.W) + 6, FMath::CeilToInt(RR.Y + RR.H) + 3));
				}
			}
			for (const TSharedPtr<FJsonObject>& S : Objects(Ref, TEXT("sliders")))
			{
				const FString Label = S->GetStringField(TEXT("label"));
				if (!InView(Field(S, TEXT("rect"))))
				{
					continue;
				}
				const TSharedPtr<SPersonalUISlider> W = P->GetSlider(Label);
				if (TestTrue(At + TEXT(": the slider ") + Label, W.IsValid()))
				{
					Check(TEXT("slider ") + Label, Of(W), Field(S, TEXT("track")), 1.0);
				}
				SkipRef(Field(S, TEXT("label_rect")), 3);
				SkipRef(Field(S, TEXT("value_rect")), 3);
				const FRefRect R = Field(S, TEXT("rect"));
				Skip.Add(FromRef(FRefRect{R.X, R.Y, R.W, 21.0 * Step / 100.0}, 3));
			}
			for (const TSharedPtr<FJsonObject>& S : Objects(Ref, TEXT("selects")))
			{
				const FString Label = S->GetStringField(TEXT("label"));
				if (!InView(Field(S, TEXT("rect"))))
				{
					continue;
				}
				const TSharedPtr<SPersonalUISelect> W = P->GetSelect(Label);
				const FRefRect RB = Field(S, TEXT("box"));
				if (TestTrue(At + TEXT(": the drop-down ") + Label, W.IsValid()))
				{
					Check(TEXT("drop-down ") + Label, Of(W->GetFace()), RB);
					AddInfo(FString::Printf(TEXT("%s: drop-down '%s' = '%s': client %d wide, reference %.2f, text %.2f css"), *At, *Label, *W->GetSelectedText(), Of(W->GetFace()).Width(), RB.W,
						PersonalUIText::CssWidth(W->GetSelectedText(), PersonalUIFonts::Font(PersonalUIFonts::Body()), 100)));
					TestEqual(At + TEXT(": ") + Label + TEXT(" shows"), W->GetSelectedText(), S->GetStringField(TEXT("value")));
					SkipWidget(W->GetFace(), -Css(3.f));
				}
				SkipRef(Field(S, TEXT("label_rect")), 3);
				SkipRef(FRefRect{RB.X + Css(3.f), RB.Y + Css(3.f), RB.W - Css(6.f), RB.H - Css(6.f)}, 0);
			}
			for (const TSharedPtr<FJsonObject>& F : Objects(Ref, TEXT("inputs")))
			{
				SkipRef(Field(F, TEXT("rect")), 0);
			}
			if (Shot.Page == EPersonalUISettingsPage::Config)
			{
				SkipWidget(P->GetField(TEXT("LegionsDatPath")), 0);
				SkipWidget(P->GetField(TEXT("ScreenshotDirectory")), 0);
			}
			for (const TSharedPtr<FJsonObject>& T : Objects(Ref, TEXT("other_text")))
			{
				SkipRef(Field(T, TEXT("rect")), 3);
			}
			for (const TSharedPtr<FJsonObject>& T : Objects(Ref, TEXT("table_head")))
			{
				SkipRef(Field(T, TEXT("rect")), -2);
			}
			for (const TSharedPtr<FJsonObject>& Row : Objects(Ref, TEXT("table_all_rows")))
			{
				const TArray<TSharedPtr<FJsonValue>>* Cells = nullptr;
				if (Row->TryGetArrayField(TEXT("cells"), Cells) && Cells->Num() > 1)
				{
					SkipRef(Field((*Cells)[0]->AsObject(), TEXT("rect")), -2);
					SkipRef(Field((*Cells)[1]->AsObject(), TEXT("rect")), -2);
				}
			}
			// Pixels.
			double Sum = 0.0;
			int64 Count = 0, Over = 0;
			FPicture Map = Client;
			for (int32 Y = 0; Y < FMath::Min(Client.H, Reference.H); ++Y)
			{
				for (int32 X = 0; X < FMath::Min(Client.W, Reference.W); ++X)
				{
					const FIntPoint Pt(X, Y);
					if (Skip.ContainsByPredicate([&Pt](const FIntRect& R) { return R.Contains(Pt); }))
					{
						continue;
					}
					const FColor A = Client.At(X, Y), B = Reference.At(X, Y);
					const int32 DR = FMath::Abs(A.R - B.R), DG = FMath::Abs(A.G - B.G), DB = FMath::Abs(A.B - B.B);
					Sum += (DR + DG + DB) / 3.0;
					++Count;
					Over += FMath::Max3(DR, DG, DB) > 24 ? 1 : 0;
					if (FMath::Max3(DR, DG, DB) > 24 && Map.Pixels.IsValidIndex(Y * Map.W + X))
					{
						Map.Pixels[Y * Map.W + X] = FColor(255, 0, 0, 255);
					}
				}
			}
			for (const FIntRect& R : Skip)
			{
				for (int32 Y = FMath::Max(0, R.Min.Y); Y < FMath::Min(Map.H, R.Max.Y); ++Y)
				{
					for (int32 X = FMath::Max(0, R.Min.X); X < FMath::Min(Map.W, R.Max.X); ++X)
					{
						FColor& C = Map.Pixels[Y * Map.W + X];
						C = FColor(C.R / 4, C.G / 4, C.B / 4 + 40, 255);
					}
				}
			}
			SavePng(Base + TEXT("_diff.png"), Map);
			const double Mean = Count ? Sum / Count : 0.0, Share = Count ? double(Over) / Count : 0.0;
			Summary.Add(FString::Printf(TEXT("%s | %d | %.2f (%s) | %.2f, %.2f%% | %dx%d, %dx%d"), Shot.Name, Step, Worst, *WorstPiece, Mean, Share * 100.0, Client.W, Client.H, Reference.W, Reference.H));
			AddInfo(Summary.Last());
			TestTrue(At + TEXT(": ") + Shot.Name + TEXT(": the client's size is the reference's"), Client.W == Reference.W && Client.H == Reference.H);
			TestTrue(FString::Printf(TEXT("%s: %s: pixels match the reference (mean %.2f, share > 24 %.2f%%)"), *At, Shot.Name, Mean, Share * 100.0), Mean <= 1.5 && Share <= 0.01);
		}
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	if (bWriteRects)
	{
		FString Json;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
		FJsonSerializer::Serialize(Written, Writer);
		FFileHelper::SaveStringToFile(Json, *(Out / TEXT("settings_rects_client.json")));
		AddInfo(TEXT("rectangles written: ") + Out / TEXT("settings_rects_client.json"));
	}
	return true;
}
#endif
