#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalUICoordinateLink.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIPlacedRect.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "Brushes/SlateColorBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Misc/SecureHash.h"
#include "Modules/ModuleManager.h"
#include "RenderingThread.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEInputBindings.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUILayoutResolver.h"
#include "UI/ACEUIResourceResolver.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Tests/Personal/PersonalUIPageRuleCheck.h"
#include "Personal/UI/PersonalUIQuests.h"
#include "Personal/UI/PersonalUIQuestsModel.h"
#include "Personal/UI/PersonalUIQuestsPage.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, stage E3: the Quests section's tests. The picture helpers are copies of the stage D, E1 and E2 ones
 * (PersonalUISpellsTests.cpp), in this file's own namespace.
 */
namespace PersonalUIQuestsTests
{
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

	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	struct FRefText
	{
		FString Text;
		FRefRect Rect;
	};

	TArray<FRefText> RefTexts(const TSharedPtr<FJsonObject>& Page, const FString& Key, const FString& TextKey)
	{
		TArray<FRefText> Out;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Page || !Page->TryGetArrayField(Key, Values))
		{
			return Out;
		}
		for (const TSharedPtr<FJsonValue>& V : *Values)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			const TArray<TSharedPtr<FJsonValue>>& R = O->GetArrayField(TEXT("rect"));
			Out.Add({O->GetStringField(TextKey), FRefRect{R[0]->AsNumber(), R[1]->AsNumber(), R[2]->AsNumber(), R[3]->AsNumber()}});
		}
		return Out;
	}

	/** The light ink's columns in an area (a text's left and right ends). */
	FIntPoint InkColumns(const FPicture& P, const FIntRect& Area, float Over = 60.f)
	{
		int32 MinX = MAX_int32, MaxX = MIN_int32;
		for (int32 Y = FMath::Max(0, Area.Min.Y); Y < FMath::Min(P.H, Area.Max.Y); ++Y)
		{
			TArray<float> Row;
			for (int32 X = FMath::Max(0, Area.Min.X); X < FMath::Min(P.W, Area.Max.X); ++X)
			{
				Row.Add(P.Luma(X, Y));
			}
			Row.Sort();
			const float Ground = Row.Num() ? Row[Row.Num() / 2] : 0.f;
			for (int32 X = FMath::Max(0, Area.Min.X); X < FMath::Min(P.W, Area.Max.X); ++X)
			{
				if (P.Luma(X, Y) > Ground + Over)
				{
					MinX = FMath::Min(MinX, X);
					MaxX = FMath::Max(MaxX, X);
				}
			}
		}
		return FIntPoint(MinX, MaxX);
	}

	FRefRect RectField(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O || !O->TryGetArrayField(Key, A) || A->Num() != 4)
		{
			return FRefRect();
		}
		return FRefRect{(*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber(), (*A)[3]->AsNumber()};
	}

	TArray<TSharedPtr<FJsonObject>> Objects(const TSharedPtr<FJsonObject>& Page, const TCHAR* Key)
	{
		TArray<TSharedPtr<FJsonObject>> Out;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Page && Page->TryGetArrayField(Key, Values))
		{
			for (const TSharedPtr<FJsonValue>& V : *Values)
			{
				Out.Add(V->AsObject());
			}
		}
		return Out;
	}

	// --- The Quests section's made-up world ----------------------------------------------------------------------------------

	constexpr int32 PlayerGuid = 0x50000001;
	constexpr int32 OtherGuid = 0x50000999;

	FPersonalUIContractSource Source(int32 Id, const TCHAR* Name, int32 Stage)
	{
		FPersonalUIContractSource S;
		S.Id = Id;
		S.Stage = Stage;
		S.bInfo = Name != nullptr;
		S.Name = Name ? Name : TEXT("");
		S.Description = FString::Printf(TEXT("The text of %s."), Name ? Name : TEXT("?"));
		S.NameNPCStart = TEXT("T'ing Setsuko");
		S.CellNPCStart = 0x2B11001Bu;
		S.OriginNPCStart = FVector3f(156.f, 40.f, 0.f);
		S.CellQuestArea = 0x2B110100u;
		S.OriginQuestArea = FVector3f(72.f, 96.f, 0.f);
		return S;
	}

	/** Eight contracts: every status word, the count form, a running repeat timer, a timed one, one the DAT does not have. */
	FPersonalUIQuestsSnapshot MakeContracts()
	{
		FPersonalUIQuestsSnapshot S;
		S.bValid = true;
		TArray<FPersonalUIContractSource> All;
		All.Add(Source(11, TEXT("Escape"), 2));
		FPersonalUIContractSource Count = Source(12, TEXT("armoredillo Hunting"), 9);
		Count.DescriptionProgress = TEXT("%d/30 Armoredillos");
		All.Add(Count);
		All.Add(Source(13, TEXT("A'nekshay Bracer Collecting"), 2));
		All.Add(Source(14, TEXT("Kill: Empowered Wisps"), 1));
		All.Add(Source(15, TEXT("Nalicana's Test"), 3));
		FPersonalUIContractSource Repeat = Source(16, TEXT("Repeat Me"), 3);
		Repeat.TimeWhenRepeats = 3600.0;
		All.Add(Repeat);
		FPersonalUIContractSource Timed = Source(17, TEXT("Timed Run"), 2);
		Timed.TimeWhenDone = 3600.0;
		Timed.Elapsed = 60.0;
		All.Add(Timed);
		FPersonalUIContractSource Unknown;
		Unknown.Id = 77;
		Unknown.Stage = 0;
		All.Add(Unknown);
		for (const FPersonalUIContractSource& Each : All)
		{
			S.Contracts.Add(PersonalUIQuestsModel::MakeContract(Each));
		}
		PersonalUIQuestsModel::Sort(S.Contracts, EPersonalUIContractSort::Name, false);
		return S;
	}

	FPersonalUIBookItem BookItem(int32 Guid, const TCHAR* Name, bool bCarried = true)
	{
		FPersonalUIBookItem B;
		B.Guid = Guid;
		B.Name = Name;
		B.bCarried = bCarried;
		B.IconId = 0x06001000 + Guid % 100;
		return B;
	}

	/** A book as the server sends it: pages with their authors (the player's, or another's). */
	FACEBookInfo MakeBook(int32 Guid, int32 MaxPages, int32 MaxChars, const TArray<TPair<FString, int32>>& Pages, bool bIgnoreAuthor = false)
	{
		FACEBookInfo B;
		B.bOpen = true;
		B.BookGuid = Guid;
		B.MaxPages = MaxPages;
		B.MaxCharsPerPage = MaxChars;
		B.NumPages = Pages.Num();
		B.CurrentPage = 0;
		for (const TPair<FString, int32>& P : Pages)
		{
			B.Pages.Add(P.Key);
			B.PageTextIncluded.Add(true);
			FACEBookPageAuthor A;
			A.Guid = P.Value;
			A.Name = P.Value == PlayerGuid ? TEXT("Gvbz") : P.Value == 0 ? TEXT("") : TEXT("Someone Else");
			A.bIgnoreAuthor = bIgnoreAuthor;
			B.PageAuthors.Add(A);
		}
		return B;
	}

	FString JournalDir(const TCHAR* Name)
	{
		return FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIQuests") / Name;
	}

	TArray<FPersonalUIJournalPage> ReadFile(const FString& Path)
	{
		FString Text;
		TArray<FPersonalUIJournalPage> Pages;
		FFileHelper::LoadFileToString(Text, *Path);
		PersonalUIQuestsModel::ParseJournal(Text, Pages);
		return Pages;
	}

	struct FQuestsFixture
	{
		PersonalUIQuests::FEnv Env;
		TSharedRef<FACESession> Session = MakeShared<FACESession>();
		TArray<int32> Opened;
		TArray<int32> Abandoned;
		TArray<FString> Chat;
		TArray<FPersonalUIConfirmForm> Asked;
		TFunction<void(const FString&)> Answer;
		FString JournalFile;
		int32 Written = 0;
		TFunction<void()> OnWritten;
		uint32 Cell = 0xA9B4001Fu;
		FVector3f Where = FVector3f(90.f, 40.f, 0.f);

		explicit FQuestsFixture(const TCHAR* Name)
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIQuests") / (FString(Name) + TEXT(".windows.json")));
			JournalFile = JournalDir(Name) / TEXT("journal.json");
			IFileManager::Get().Delete(*JournalFile, false, true, true);
			Env.Session = [this]() -> FACESession* { return &Session.Get(); };
			Env.OpenBook = [this](int32 Guid) { Opened.Add(Guid); };
			Env.SendAbandon = [this](int32 Id) { Abandoned.Add(Id); };
			Env.Chat = [this](const FString& Text) { Chat.Add(Text); };
			Env.Ask = [this](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
			{
				Asked.Add(Form);
				Answer = OnAnswer;
				return true;
			};
			Env.Position = [this](uint32& OutCell, FVector3f& OutWhere)
			{
				OutCell = Cell;
				OutWhere = Where;
				return true;
			};
			Env.JournalPath = [this] { return JournalFile; };
			Env.JournalWritten = [this]
			{
				++Written;
				if (OnWritten)
				{
					OnWritten();
				}
			};
			Env.Icons = [](const FPersonalUIBookItem&)
			{
				static const FSlateColorBrush Under(FLinearColor(FColor(0x4a, 0x2e, 0x1c)));
				static const FSlateColorBrush Icon(FLinearColor(FColor(0x3a, 0x8a, 0x6a)));
				FPersonalUIBackpackIcons Out;
				Out.Under = &Under;
				Out.Icon = &Icon;
				return Out;
			};
			PersonalUIQuests::ResetForTests();
			PersonalUIQuests::SetEnvForTests(&Env);
		}
		~FQuestsFixture()
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIQuests::Tick(0.f);
			PersonalUIQuests::SetEnvForTests(nullptr);
			PersonalUIQuests::SetSnapshotForTests(nullptr);
			PersonalUIQuests::ResetForTests();
			SPersonalUIQuestsPage::SetLabelsForTests(FString());
			PersonalUIControls::SetListInPlaceForTests(false);
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
		}

		/** The open question's answer (its button). */
		void Reply(const FString& Button)
		{
			if (Answer)
			{
				const TFunction<void(const FString&)> Do = Answer;
				Answer = nullptr;
				Do(Button);
			}
		}

		void OpenBook(const FACEBookInfo& Book)
		{
			FPersonalNewInterface::SetBookForTests(*Session, PlayerGuid, Book);
			PersonalUIQuests::ReadNow();
		}
	};

	int32 Section()
	{
		return PersonalUIMenu::FindSection(TEXT("Quests"));
	}

	TSharedPtr<SPersonalUIQuestsPage> PageOf(const FString& Id)
	{
		TSharedPtr<SPersonalUIQuestsPage> Found;
		for (const TSharedRef<SPersonalUIQuestsPage>& P : PersonalUIQuests::Pages())
		{
			if (P->GetWindowId() == Id)
			{
				Found = P;
			}
		}
		return Found;
	}

	FString Open(EPersonalUIQuestsPage Page, bool bNew = true)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		if (bNew || Front.IsEmpty())
		{
			return PersonalUIMenu::OpenNew(Section(), int32(Page), Front, TEXT("test"));
		}
		PersonalUIMenu::Show(Front, Section(), int32(Page), TEXT("test"));
		return Front;
	}

	FString Join(const TArray<FString>& Parts)
	{
		return FString::Join(Parts, TEXT(", "));
	}

	FString TextOf(const TSharedPtr<SWidget>& W)
	{
		if (!W)
		{
			return FString();
		}
		if (W->GetType() == FName(TEXT("STextBlock")))
		{
			return StaticCastSharedPtr<STextBlock>(W)->GetText().ToString();
		}
		FChildren* Children = W->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			const FString T = TextOf(Children->GetChildAt(I));
			if (!T.IsEmpty())
			{
				return T;
			}
		}
		return FString();
	}

	FString Names(const SPersonalUIQuestsPage& P)
	{
		TArray<FString> Out;
		for (const int32 Id : P.GetContractIds())
		{
			const FPersonalUIContract* C = P.GetShown().FindContract(Id);
			Out.Add(C ? C->Name : FString::FromInt(Id));
		}
		return Join(Out);
	}

	FString Titles(const TArray<FPersonalUIJournalPage>& Pages)
	{
		TArray<FString> Out;
		for (const FPersonalUIJournalPage& P : Pages)
		{
			Out.Add(P.Title);
		}
		return Join(Out);
	}

	FString Timers(const TArray<FPersonalUIJournalPage>& Pages)
	{
		TArray<FString> Out;
		for (const FPersonalUIJournalPage& P : Pages)
		{
			Out.Add(FString::Printf(TEXT("%s %g/%g/%g/%.1f"), *P.Title, P.Days, P.Hours, P.Minutes, P.TimerEnd));
		}
		return Join(Out);
	}

	/** Three pages in retail's file, one with a running timer and one with its days, hours and minutes set. */
	TArray<FPersonalUIJournalPage> StartPages()
	{
		TArray<FPersonalUIJournalPage> Pages;
		FPersonalUIJournalPage A;
		A.Title = TEXT("Notes");
		A.Notes = TEXT("Soul-Imbued steel disc = right portal");
		A.Location = TEXT("None");
		FPersonalUIJournalPage B;
		B.Title = TEXT("Commands");
		B.Label = TEXT("cmd");
		B.Notes = TEXT("@lifestone");
		B.Days = 1;
		B.Hours = 2;
		B.Minutes = 3;
		B.TimerEnd = 1764260000.0;
		FPersonalUIJournalPage C;
		C.Title = TEXT("Startup");
		C.Notes = TEXT("Buy STARTUP kits");
		C.Location = TEXT("Holtburg");
		C.Days = 0;
		C.Hours = 5;
		C.Minutes = 0;
		Pages.Add(A);
		Pages.Add(B);
		Pages.Add(C);
		return Pages;
	}

	void WriteFile(const FString& Path, const TArray<FPersonalUIJournalPage>& Pages)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		FFileHelper::SaveStringToFile(PersonalUIQuestsModel::WriteJournal(Pages), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Logic (-nullrhi)

// Retail's contract words, coordinates, timing and order; the journal's file, search, record, new, delete and move; the books' rules.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIQuestsModelTest, "ACE.Personal.UI.Quests.Model",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIQuestsModelTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIQuestsTests;
	using namespace PersonalUIQuestsModel;
	// --- Contracts: the status words (retail's), the count form, the repeat timer, the name and contact fallbacks.
	TestEqual(TEXT("Stage 1: Available"), StatusText(Source(1, TEXT("A"), 1)), FString(TEXT("Available")));
	TestEqual(TEXT("Stage 2: In Progress"), StatusText(Source(1, TEXT("A"), 2)), FString(TEXT("In Progress")));
	TestEqual(TEXT("Stage 3: Done"), StatusText(Source(1, TEXT("A"), 3)), FString(TEXT("Done")));
	FPersonalUIContractSource Flag = Source(1, TEXT("A"), 3);
	Flag.QuestFlagRepeatTime = TEXT("RepeatFlag");
	TestEqual(TEXT("Stage 3 with the DAT's repeat flag: Available"), StatusText(Flag), FString(TEXT("Available")));
	FPersonalUIContractSource Rep = Source(1, TEXT("A"), 3);
	Rep.TimeWhenRepeats = 90005.0;
	Rep.Elapsed = 0.0;
	TestEqual(TEXT("A running repeat timer: Done (1d 1h 5s to Repeat), zero units left out"), StatusText(Rep), FString(TEXT("Done (1d 1h 5s to Repeat)")));
	Rep.Elapsed = 90010.0;
	TestEqual(TEXT("The repeat timer run out: Available"), StatusText(Rep), FString(TEXT("Available")));
	FPersonalUIContractSource Count = Source(1, TEXT("A"), 9);
	Count.DescriptionProgress = TEXT("%d/30 Armoredillos (100%%)");
	TestEqual(TEXT("Stage 4 and up: the DAT's progress text with stage - 4"), StatusText(Count), FString(TEXT("5/30 Armoredillos (100%)")));
	TestEqual(TEXT("Stage 0: nothing"), StatusText(Source(1, TEXT("A"), 0)), FString());
	TestEqual(TEXT("Retail's repeat time: months of 30 days"), RepeatTime(2592000.0 + 61.0), FString(TEXT("1mo 1m 1s")));
	FPersonalUIContractSource None;
	None.Id = 77;
	const FPersonalUIContract Unknown = MakeContract(None);
	TestEqual(TEXT("No DAT entry: Contract <id>, - for the contact and the places, no text"), Unknown.Name + TEXT("|") + Unknown.Contact + TEXT("|") + Unknown.ContactLocation + TEXT("|")
		+ Unknown.QuestArea + TEXT("|") + Unknown.Text, FString(TEXT("Contract 77|-|-|-|")));
	TestEqual(TEXT("Coordinates: no cell is -"), Coordinates(0, FVector3f::ZeroVector), FString(TEXT("-")));
	// Cell 0x2B11: block x 43, y 17: NS = (17*192 + 40)/240 - 102 = -88.233, EW = (43*192 + 156)/240 - 102 = -66.95.
	// Map build 2: Waypoint's math (retail's contract formula gave 88.23S, 66.95W here, 0.05 off).
	TestEqual(TEXT("Coordinates with two decimals, a comma, by Waypoint's math"), Coordinates(0x2B11001Bu, FVector3f(156.f, 40.f, 0.f)), FString(TEXT("88.18S, 66.90W")));
	TestEqual(TEXT("Timing: the card's Not Timed"), TimingText(Source(1, TEXT("A"), 2)), FString(TEXT("Not Timed")));
	FPersonalUIContractSource Timed = Source(1, TEXT("A"), 2);
	Timed.TimeWhenDone = 3600.0;
	Timed.Elapsed = 60.0;
	TestEqual(TEXT("Timing: retail's Time left"), TimingText(Timed), FString(TEXT("Time left: 0d 00:59:00")));
	Timed = Source(1, TEXT("A"), 3);
	Timed.TimeWhenRepeats = 93784.0;
	TestEqual(TEXT("Timing: retail's Available in"), TimingText(Timed), FString(TEXT("Available in: 1d 02:03:04")));
	TestTrue(TEXT("Tones: In Progress green, a count ink, Available and Done muted"), Tone(TEXT("In Progress"), 2) == EPersonalUIContractTone::Progress
		&& Tone(TEXT("5/30 Armoredillos"), 9) == EPersonalUIContractTone::Ink && Tone(TEXT("Available"), 1) == EPersonalUIContractTone::Muted
		&& Tone(TEXT("Done (1h 0s to Repeat)"), 3) == EPersonalUIContractTone::Muted);

	// --- The order: by name ignoring case, then the id; by status (a running repeat timer as Done, then the time left); reversed.
	FPersonalUIQuestsSnapshot S = MakeContracts();
	auto Order = [](const TArray<FPersonalUIContract>& All)
	{
		TArray<FString> Out;
		for (const FPersonalUIContract& C : All)
		{
			Out.Add(C.Name);
		}
		return FString::Join(Out, TEXT(", "));
	};
	TestEqual(TEXT("Retail's first order: the name, ignoring case"), Order(S.Contracts),
		FString(TEXT("A'nekshay Bracer Collecting, armoredillo Hunting, Contract 77, Escape, Kill: Empowered Wisps, Nalicana's Test, Repeat Me, Timed Run")));
	TArray<FPersonalUIContract> ByStatus = S.Contracts;
	Sort(ByStatus, EPersonalUIContractSort::Status, false);
	TestEqual(TEXT("By status: the shown text, a running repeat timer after Done, then the name"), Order(ByStatus),
		FString(TEXT("Contract 77, armoredillo Hunting, Kill: Empowered Wisps, Nalicana's Test, Repeat Me, A'nekshay Bracer Collecting, Escape, Timed Run")));
	Sort(ByStatus, EPersonalUIContractSort::Status, true);
	TestEqual(TEXT("By status, reversed"), Order(ByStatus),
		FString(TEXT("Timed Run, Escape, A'nekshay Bracer Collecting, Repeat Me, Nalicana's Test, Kill: Empowered Wisps, armoredillo Hunting, Contract 77")));
	TArray<FPersonalUIContract> Same = {MakeContract(Source(5, TEXT("Twin"), 2)), MakeContract(Source(3, TEXT("twin"), 2))};
	Sort(Same, EPersonalUIContractSort::Name, false);
	TestEqual(TEXT("The same name: the id"), Same[0].Id, 3);
	EPersonalUIContractSort By = EPersonalUIContractSort::Name;
	bool bReverse = false;
	ClickHead(EPersonalUIContractSort::Name, By, bReverse);
	TestTrue(TEXT("A click on the sorted column reverses"), By == EPersonalUIContractSort::Name && bReverse);
	ClickHead(EPersonalUIContractSort::Status, By, bReverse);
	TestTrue(TEXT("A click on another column sorts by it, not reversed"), By == EPersonalUIContractSort::Status && !bReverse);
	ClickHead(EPersonalUIContractSort::Status, By, bReverse);
	TestTrue(TEXT("A second click reverses it"), By == EPersonalUIContractSort::Status && bReverse);

	// --- Journal: retail's file (name, format, the timer kept), search, Record's form, New, Delete, Move.
	TestEqual(TEXT("The file's name: the MD5 of <server>:<character id as 8 hex digits>"), JournalFileName(TEXT("Local Test"), 0x5000000A),
		FMD5::HashAnsiString(TEXT("Local Test:5000000A")) + TEXT(".json"));
	const TArray<FPersonalUIJournalPage> Start = StartPages();
	const FString Written = WriteJournal(Start);
	TArray<FPersonalUIJournalPage> Back;
	TestTrue(TEXT("The file reads"), ParseJournal(Written, Back));
	TestTrue(TEXT("Read and written back as it was, the timer's data included"), Back == Start && WriteJournal(Back) == Written);
	TestTrue(TEXT("Retail's fields"), Written.Contains(TEXT("\"label\"")) && Written.Contains(TEXT("\"title\"")) && Written.Contains(TEXT("\"notes\""))
		&& Written.Contains(TEXT("\"location\"")) && Written.Contains(TEXT("\"days\"")) && Written.Contains(TEXT("\"hours\"")) && Written.Contains(TEXT("\"minutes\""))
		&& Written.Contains(TEXT("\"timerEnd\"")));
	TestEqual(TEXT("Search: the label (cmd)"), Filter(Start, TEXT("cmd")), TArray<int32>{1});
	TestEqual(TEXT("Search: the title and the notes, ignoring case (startup)"), Filter(Start, TEXT("startup")), TArray<int32>{2});
	TestEqual(TEXT("Search: the notes (portal)"), Filter(Start, TEXT("PORTAL")), TArray<int32>{0});
	TestEqual(TEXT("Search: not the location (Holtburg)"), Filter(Start, TEXT("Holtburg")).Num(), 0);
	TestEqual(TEXT("Search: empty shows every page"), Filter(Start, TEXT("")).Num(), 3);
	// Cell 0xA9B4: block x 169, y 180: NS = (180*192 + 40)/240 - 102.4 = 41.77, EW = (169*192 + 90)/240 - 102.4 = 33.18.
	TestEqual(TEXT("Record: retail's Add form (one decimal, a space, no comma)"), RecordText(0xA9B4001Fu, FVector3f(90.f, 40.f, 0.f)), FString(TEXT("41.8N 33.2E")));
	TArray<FPersonalUIJournalPage> Edit = Start;
	const int32 New = AddPage(Edit);
	TestTrue(TEXT("New: an empty page at the end, its timer empty"), New == 3 && Edit[3] == FPersonalUIJournalPage());
	int32 At = 0;
	TestFalse(TEXT("Move Page Up: not at the first page"), MovePage(Edit, At, -1));
	TestTrue(TEXT("Move Page Down: the page and the next change places"), MovePage(Edit, At, 1) && At == 1 && Edit[0].Title == TEXT("Commands") && Edit[1].Title == TEXT("Notes"));
	At = 3;
	TestFalse(TEXT("Move Page Down: not at the last page"), MovePage(Edit, At, 1));
	TArray<FPersonalUIJournalPage> One = {Start[0]};
	At = 0;
	DeletePage(One, At);
	TestTrue(TEXT("Delete the last page: one blank page"), One.Num() == 1 && One[0] == FPersonalUIJournalPage() && At == 0);
	TestEqual(TEXT("The question's text"), DeletePageText(Start[1], 1), FString(TEXT("Delete Commands?")));
	TestEqual(TEXT("The question's text, no title"), DeletePageText(FPersonalUIJournalPage(), 4), FString(TEXT("Delete Page 5?")));

	// --- Books.
	TestTrue(TEXT("A book: ObjectDescriptionFlags 0x100"), IsBook(0x100 | 0x10) && !IsBook(0x10));
	FPersonalUIOpenBook Book;
	Book.bOpen = true;
	Book.NumPages = 2;
	Book.MaxPages = 3;
	TestEqual(TEXT("The Page dropdown"), Join(PageOptions(Book)), FString(TEXT("Page 1 of 2, Page 2 of 2")));
	TestTrue(TEXT("New Page below the limit"), CanAddPage(Book));
	Book.bWritePending = true;
	TestTrue(TEXT("New Page available while a write waits (the click waits for the answer; 2026-11-28)"), CanAddPage(Book));
	Book.bWritePending = false;
	Book.bRefreshRequired = true;
	TestTrue(TEXT("New Page available while the book is read again after a new page"), CanAddPage(Book));
	Book.bRefreshRequired = false;
	Book.NumPages = 3;
	TestFalse(TEXT("New Page not at the limit (the server would not answer)"), CanAddPage(Book));
	TestEqual(TEXT("A line break counts one character"), TextLength(TEXT("ab\r\ncd")), 5);
	TestEqual(TEXT("Cut at the limit"), LimitText(TEXT("abcdef"), 4), FString(TEXT("abcd")));
	TestEqual(TEXT("Author: Unknown when the server names none"), AuthorText(FString()) + TEXT("|") + AuthorText(TEXT("Gvbz")), FString(TEXT("Unknown|Gvbz")));
	TestEqual(TEXT("Delete Page <n>?"), DeleteBookPageText(1), FString(TEXT("Delete Page 2?")));
	return true;
}

// The Contracts page: the list, the selection, every value, the sort, Abandon and its question, no contracts.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIQuestsContractsTest, "ACE.Personal.UI.Quests.Contracts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIQuestsContractsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIQuestsTests;
	FQuestsFixture F(TEXT("Contracts"));
	FPersonalUIQuestsSnapshot S = MakeContracts();
	PersonalUIQuests::SetSnapshotForTests(&S);
	const FString Id = Open(EPersonalUIQuestsPage::Contracts);
	TSharedPtr<SPersonalUIQuestsPage> P = PageOf(Id);
	if (!TestTrue(TEXT("The Contracts page"), P.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("The list in retail's order"), Names(*P),
		FString(TEXT("A'nekshay Bracer Collecting, armoredillo Hunting, Contract 77, Escape, Kill: Empowered Wisps, Nalicana's Test, Repeat Me, Timed Run")));
	TestEqual(TEXT("The head: Contract, Status"), TextOf(P->GetHeadBoxes()[0]) + TEXT(",") + TextOf(P->GetHeadBoxes()[1]), FString(TEXT("Contract,Status")));
	TestEqual(TEXT("The first contract is selected when the page opens"), P->GetSelectedContract(), 13);
	TestTrue(TEXT("Its row is drawn selected"), P->GetContractRow(13) && P->GetContractRow(13)->IsSelected());
	TestEqual(TEXT("The row's cells: the name and the status"), TextOf(P->GetContractCells(12)[0]) + TEXT("|") + TextOf(P->GetContractCells(12)[1]),
		FString(TEXT("armoredillo Hunting|5/30 Armoredillos")));
	auto Values = [&P]()
	{
		TArray<FString> Out;
		for (const TSharedPtr<SPersonalUICharacterRow>& Row : P->GetStatRows())
		{
			// Map build 2: a place with a map point is drawn by its link.
			FString Value = Row->GetValueText();
			const int32 Link = Row->GetLabelText() == TEXT("Contact Location") ? 0 : Row->GetLabelText() == TEXT("Quest Area") ? 1 : INDEX_NONE;
			if (Value.IsEmpty() && P->GetContractLinks().IsValidIndex(Link) && P->GetContractLinks()[Link]->GetVisibility() == EVisibility::Visible)
			{
				Value = P->GetContractLinks()[Link]->GetText();
			}
			Out.Add(Row->GetLabelText() + TEXT("=") + Value);
		}
		return FString::Join(Out, TEXT("; "));
	};
	TestEqual(TEXT("The first row: Contract, the selected contract's name"), P->GetContractNameRow()->GetLabelText() + TEXT("=") + FString::Join(P->GetContractNameLines(), TEXT("|")),
		FString(TEXT("Contract=A'nekshay Bracer Collecting")));
	TestEqual(TEXT("The card's rows and their values"), Values(),
		FString(TEXT("Status=In Progress; Contact=T'ing Setsuko; Contact Location=88.18S, 66.90W; Quest Area=87.95S, 67.25W; Timing=Not Timed")));
	TestEqual(TEXT("The text"), FString::Join(P->GetContractTextLines(), TEXT(" ")), FString(TEXT("The text of A'nekshay Bracer Collecting.")));
	{
		// Map build 2 (standards 5.7): both places by Waypoint's math, as links. A click sets the destination and centers the Map
		// page's view on it; the Map page is not opened.
		PersonalUIMapDestination::ResetForTests();
		PersonalUIWorld::ResetForTests();
		const FPersonalUIContract* Shown = PersonalUIQuests::Current().FindContract(13);
		const TArray<TSharedPtr<SPersonalUICoordinateLink>>& Links = P->GetContractLinks();
		if (TestTrue(TEXT("Contact Location and Quest Area are links"), Shown && Shown->bContactPoint && Shown->bAreaPoint && Links.Num() == 2 && Links[0]->GetVisibility() == EVisibility::Visible
			&& Links[1]->GetVisibility() == EVisibility::Visible))
		{
			FACEPosition Contact, Area;
			Contact.CellId = int32(0x2B11001Bu);
			Contact.Location = FVector(156.0, 40.0, 0.0);
			Area.CellId = int32(0x2B110100u);
			Area.Location = FVector(72.0, 96.0, 0.0);
			TestEqual(TEXT("Contact Location is Waypoint's text of the place"), Links[0]->GetText(), ACEWaypoint::Format(ACEWaypoint::Coordinates(Contact)));
			TestEqual(TEXT("Quest Area is Waypoint's text of the place"), Links[1]->GetText(), ACEWaypoint::Format(ACEWaypoint::Coordinates(Area)));
			TestTrue(TEXT("the rows themselves draw no value for them"), P->GetStatRows()[2]->GetValueText().IsEmpty() && P->GetStatRows()[3]->GetValueText().IsEmpty());
			TestTrue(TEXT("a link at rest is drawn in the chat rows' link blue"), Links[0]->GetColor() == FLinearColor(.18f, .72f, 1.f) && !Links[0]->IsLowered());
			TestTrue(TEXT("its hover and held looks differ from it"), SPersonalUICoordinateLink::Color(EPersonalUIPressLook::Hover) != SPersonalUICoordinateLink::Color(EPersonalUIPressLook::Ready)
				&& SPersonalUICoordinateLink::Color(EPersonalUIPressLook::Held) != SPersonalUICoordinateLink::Color(EPersonalUIPressLook::Ready));
			const int32 Windows = PersonalUIMenu::OpenWindows().Num();
			const double Zoom = PersonalUIWorld::ZoomMeters(false);
			Links[0]->Click();
			TestTrue(TEXT("a click on Contact Location: the destination, named after the contact, outdoors"), PersonalUIMapDestination::Has()
				&& PersonalUIMapDestination::Get().Coordinates.Equals(ACEWaypoint::Coordinates(Contact), 1e-9) && PersonalUIMapDestination::Get().Name == TEXT("T'ing Setsuko")
				&& PersonalUIMapDestination::Get().DungeonLandblock == 0);
			TestTrue(TEXT("the Map page's view is centered on it, its zoom kept"), !PersonalUIWorld::IsFollowing() && PersonalUIWorld::Center().Equals(ACEWaypoint::Coordinates(Contact), 1e-9)
				&& PersonalUIWorld::ZoomMeters(false) == Zoom);
			Links[1]->Click();
			TestTrue(TEXT("a click on Quest Area: the destination with the dungeon's landblock (an indoor cell)"), PersonalUIMapDestination::Get().Coordinates.Equals(ACEWaypoint::Coordinates(Area), 1e-9)
				&& PersonalUIMapDestination::Get().DungeonLandblock == 0x2B110000u && PersonalUIMapDestination::Get().Name == TEXT("A'nekshay Bracer Collecting"));
			TestEqual(TEXT("the Map page is not opened"), PersonalUIMenu::OpenWindows().Num(), Windows);
		}
		PersonalUIMapDestination::ResetForTests();
		PersonalUIWorld::ResetForTests();
	}
	TestTrue(TEXT("Abandon is available"), P->GetAbandon() && P->GetAbandon()->CanAct());
	// A click selects; the right side follows.
	P->GetContractRow(16)->Click();
	TestEqual(TEXT("A click selects"), P->GetSelectedContract(), 16);
	TestEqual(TEXT("A running repeat timer"), Values(),
		FString(TEXT("Status=Done (1h 0s to Repeat); Contact=T'ing Setsuko; Contact Location=88.18S, 66.90W; Quest Area=87.95S, 67.25W; Timing=Available in: 0d 01:00:00")));
	P->GetContractRow(17)->Click();
	TestTrue(TEXT("A timed contract"), Values().EndsWith(TEXT("Timing=Time left: 0d 00:59:00")));
	P->GetContractRow(77)->Click();
	TestEqual(TEXT("A contract the DAT does not have"), FString::Join(P->GetContractNameLines(), TEXT("|")) + TEXT(" | ") + Values(),
		FString(TEXT("Contract 77 | Status=; Contact=-; Contact Location=-; Quest Area=-; Timing=Not Timed")));
	// A layout pass: a widget's visibility is read then.
	P->SlatePrepass(1.f);
	TestTrue(TEXT("a place that is - is no link"), P->GetContractLinks().Num() == 2 && P->GetContractLinks()[0]->GetVisibility() == EVisibility::Collapsed
		&& P->GetContractLinks()[1]->GetVisibility() == EVisibility::Collapsed);
	TestEqual(TEXT("No text"), P->GetContractTextLines().Num(), 0);
	// Kept while the window is open (another page and back).
	PersonalUIMenu::Show(Id, Section(), int32(EPersonalUIQuestsPage::Journal), TEXT("test"));
	PersonalUIMenu::Show(Id, Section(), int32(EPersonalUIQuestsPage::Contracts), TEXT("test"));
	P = PageOf(Id);
	TestEqual(TEXT("The selection is kept while the window is open"), P ? P->GetSelectedContract() : 0, 77);

	// The sort: a click on a head sorts by it, a second click reverses (retail's).
	P->GetHeads()[1]->Click();
	TestEqual(TEXT("A click on Status: by status"), Names(*P),
		FString(TEXT("Contract 77, armoredillo Hunting, Kill: Empowered Wisps, Nalicana's Test, Repeat Me, A'nekshay Bracer Collecting, Escape, Timed Run")));
	P->GetHeads()[1]->Click();
	TestEqual(TEXT("Status again: reversed"), Names(*P),
		FString(TEXT("Timed Run, Escape, A'nekshay Bracer Collecting, Repeat Me, Nalicana's Test, Kill: Empowered Wisps, armoredillo Hunting, Contract 77")));
	P->GetHeads()[0]->Click();
	TestEqual(TEXT("A click on Contract: by name, not reversed"), Names(*P),
		FString(TEXT("A'nekshay Bracer Collecting, armoredillo Hunting, Contract 77, Escape, Kill: Empowered Wisps, Nalicana's Test, Repeat Me, Timed Run")));
	P->GetHeads()[0]->Click();
	TestEqual(TEXT("Contract again: reversed"), Names(*P),
		FString(TEXT("Timed Run, Repeat Me, Nalicana's Test, Kill: Empowered Wisps, Escape, Contract 77, armoredillo Hunting, A'nekshay Bracer Collecting")));
	TestEqual(TEXT("The selection stays with its contract"), P->GetSelectedContract(), 77);
	P->GetHeads()[0]->Click();

	// Abandon asks first: Abandon Contract, Abandon <contract>?, Cancel then Abandon; Cancel, Escape and the close box do nothing.
	P->GetContractRow(11)->Click();
	P->GetAbandon()->Click();
	if (TestEqual(TEXT("Abandon asks"), F.Asked.Num(), 1))
	{
		const FPersonalUIConfirmForm& Q = F.Asked[0];
		TestEqual(TEXT("The question"), Q.Title + TEXT(" | ") + Q.Text + TEXT(" | ") + Join(Q.Buttons) + TEXT(" | ") + Q.Cancel,
			FString(TEXT("Abandon Contract | Abandon <Name>Escape</>? | Cancel, Abandon | Cancel")));
	}
	F.Reply(TEXT("Cancel"));
	TestEqual(TEXT("Cancel: nothing sent"), F.Abandoned.Num(), 0);
	P->GetAbandon()->Click();
	PersonalUIQuests::AnswerQuestion(TEXT("escape"));
	TestEqual(TEXT("Escape: nothing sent"), F.Abandoned.Num(), 0);
	P->GetAbandon()->Click();
	PersonalUIQuests::AnswerQuestion(TEXT("close"));
	TestEqual(TEXT("The close box: nothing sent"), F.Abandoned.Num(), 0);
	P->GetAbandon()->Click();
	F.Reply(TEXT("Abandon"));
	TestEqual(TEXT("Abandon: retail's abandon for the selected contract"), F.Abandoned, TArray<int32>{11});
	// The server removes it: the first contract is selected.
	FPersonalUIQuestsSnapshot After = S;
	After.Contracts.RemoveAll([](const FPersonalUIContract& C) { return C.Id == 11; });
	PersonalUIQuests::SetSnapshotForTests(&After);
	TestTrue(TEXT("Gone from the list"), !P->GetContractIds().Contains(11) && P->GetContractIds().Num() == 7);
	TestEqual(TEXT("The first contract is selected"), P->GetSelectedContract(), 13);

	// No contracts: the list says so, the right side shows nothing, Abandon is not there.
	FPersonalUIQuestsSnapshot Empty;
	Empty.bValid = true;
	PersonalUIQuests::SetSnapshotForTests(&Empty);
	TestEqual(TEXT("No contracts: the list's line"), TextOf(P->GetEmptyLine()), FString(TEXT("No active contracts.")));
	TestTrue(TEXT("No contracts: the right side shows nothing"), !P->GetContractNameRow() && !P->GetContractNameBox() && P->GetStatRows().Num() == 0 && !P->GetAbandon() && !P->GetContractText());
	TestFalse(TEXT("No contracts: Abandon cannot be asked"), PersonalUIQuests::AskAbandon(0, TEXT("test")));
	// Forgotten when the window closes.
	P.Reset();
	PersonalUIMenu::Close(Id, TEXT("test"));
	PersonalUIQuests::Tick(0.f);
	TestEqual(TEXT("The selection is forgotten when the window closes"), PersonalUIQuests::SelectedContract(Id), 0);
	return true;
}

// Package check (gvbz, 2026-12-12, Contracts_Heading_Options.png 2): the selected contract's name is the first value row: Contract at the left,
// the name at the right on the values' right edge, wrapped, what is under it lower by the further lines. Every name of the client's data and
// made-up ones (one long word, a very long name) at every step: each line fits its column, nothing is past the panel or over another piece.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIQuestsContractNameTest, "ACE.Personal.UI.Quests.ContractName",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIQuestsContractNameTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIQuestsTests;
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
	PersonalUIFonts::FSpec Bold = PersonalUIFonts::Body();
	Bold.bBold = true;
	FString Longest;
	int32 Names = 0;
	for (uint32 Id = 1; Id <= 4000; ++Id)
	{
		if (const FACEDatContractInfo* Info = Dat->GetContractInfo(Id))
		{
			++Names;
			Longest = PersonalUIFonts::WidthPx(Info->Name, Bold, 100) > PersonalUIFonts::WidthPx(Longest, Bold, 100) ? Info->Name : Longest;
		}
	}
	AddInfo(FString::Printf(TEXT("%d contracts in the client's data; the longest name is '%s' (%d px at 100%%)"), Names, *Longest, PersonalUIFonts::WidthPx(Longest, Bold, 100)));
	TestTrue(TEXT("the contract table read"), Names > 100 && !Longest.IsEmpty());
	FString Word, Endless;
	for (int32 I = 0; I < 60; ++I)
	{
		Word += TEXT("W");
		Endless += TEXT("Collecting Bracers ");
	}
	const FString Gvbz(TEXT("A'nekshay Bracer Collecting: Lost City of Neftet"));
	struct FCase { FString Name; int32 Lines; };
	const FCase Cases[] = {{TEXT("Escape"), 1}, {TEXT("A'nekshay Bracer Collecting"), 1}, {Gvbz, 2}, {Longest, 0}, {Word, 0}, {Endless.TrimEnd(), 0}};
	FQuestsFixture F(TEXT("ContractName"));
	FPersonalUIQuestsSnapshot S;
	S.bValid = true;
	for (int32 I = 0; I < UE_ARRAY_COUNT(Cases); ++I)
	{
		S.Contracts.Add(PersonalUIQuestsModel::MakeContract(Source(100 + I, *Cases[I].Name, 2)));
	}
	auto Css = [](float V, int32 Step) { return PersonalUISizes::CssPx(V, Step); };
	for (int32 Step = PersonalUISizes::MinStep; Step <= PersonalUISizes::MaxStep; ++Step)
	{
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIScale::SetTestStep(Step);
		PersonalUIQuests::SetSnapshotForTests(&S);
		const TSharedPtr<SPersonalUIQuestsPage> P = PageOf(Open(EPersonalUIQuestsPage::Contracts));
		if (!TestTrue(FString::Printf(TEXT("%d%%: the page"), Step), P.IsValid()))
		{
			return false;
		}
		const FIntPoint Page = P->GetCanvas()->GetSizePx();
		const int32 Foot = Page.Y - Css(16.f, Step);
		int32 StatusOfShort = 0;
		for (int32 I = 0; I < UE_ARRAY_COUNT(Cases); ++I)
		{
			P->SelectContract(100 + I);
			const FString At = FString::Printf(TEXT("%d%%, '%s'"), Step, *Cases[I].Name.Left(30));
			const TArray<FString>& Lines = P->GetContractNameLines();
			const FIntRect Row = PersonalUIPlacedRect::Of(P->GetContractNameRow()), Name = PersonalUIPlacedRect::Of(P->GetContractNameBox());
			const FIntRect Status = PersonalUIPlacedRect::Of(P->GetStatRows()[0]), Last = PersonalUIPlacedRect::Of(P->GetStatRows().Last()), Button = PersonalUIPlacedRect::Of(P->GetAbandon());
			const int32 LineH = PersonalUIFonts::LineHeightPx(Bold, Step);
			if (Cases[I].Lines)
			{
				TestEqual(At + TEXT(": its lines"), Lines.Num(), Cases[I].Lines);
			}
			for (const FString& Line : Lines)
			{
				TestTrue(At + TEXT(": a line fits the name's column: ") + Line, PersonalUIFonts::WidthPx(Line, Bold, Step) <= Name.Width());
			}
			// Every letter is shown (a very long name may end in three dots).
			const FString Whole = FString::Join(Lines, TEXT("")).Replace(TEXT(" "), TEXT("")), Wanted = Cases[I].Name.Replace(TEXT(" "), TEXT(""));
			TestTrue(At + TEXT(": the whole name, or cut with three dots on the page's last room"), Whole == Wanted || (I == UE_ARRAY_COUNT(Cases) - 1 && Whole.EndsWith(TEXT("..."))));
			TestTrue(At + TEXT(": inside the panel"), Name.Min.X > Row.Min.X && Name.Max.X == Row.Max.X - Css(8.f, Step) && Row.Max.X == Status.Max.X && Row.Max.X <= Page.X - Css(16.f, Step) + 1);
			TestTrue(At + TEXT(": the label is clear of the name"), Row.Min.X + Css(8.f, Step) + PersonalUIFonts::WidthPx(TEXT("Contract"), PersonalUIFonts::Body(), Step) < Name.Min.X);
			TestEqual(At + TEXT(": the name's height, a text line each"), Name.Height(), LineH * Lines.Num());
			TestTrue(At + TEXT(": the rows under it"), Status.Min.Y >= Name.Max.Y && Last.Max.Y <= Button.Min.Y && Button.Max.Y <= Foot + 1);
			if (I == 0)
			{
				StatusOfShort = Status.Min.Y;
			}
			TestTrue(At + TEXT(": the rows move down by the further lines"), FMath::Abs(Status.Min.Y - StatusOfShort - LineH * (Lines.Num() - 1)) <= 1);
		}
	}
	return true;
}

// The Journal page: the same file as retail's journal; saving as typed; search, Reset, New, Delete (asks), the move gems, Record;
// the timer's data kept through every change; keys typed in its fields do not reach the game.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIQuestsJournalTest, "ACE.Personal.UI.Quests.Journal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIQuestsJournalTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIQuestsTests;
	FQuestsFixture F(TEXT("Journal"));
	FPersonalUIQuestsSnapshot S;
	S.bValid = true;
	PersonalUIQuests::SetSnapshotForTests(&S);
	WriteFile(F.JournalFile, StartPages());
	const FString Id = Open(EPersonalUIQuestsPage::Journal);
	TSharedPtr<SPersonalUIQuestsPage> P = PageOf(Id);
	if (!TestTrue(TEXT("The Journal page"), P.IsValid()))
	{
		return false;
	}
	const FString Commands = TEXT("Commands 1/2/3/1764260000.0");
	auto TimerKept = [&](const TCHAR* After)
	{
		const TArray<FPersonalUIJournalPage> Now = ReadFile(F.JournalFile);
		const FString All = Timers(Now);
		TestTrue(FString::Printf(TEXT("%s: the timer's data in the file is unchanged (%s)"), After, *All), All.Contains(Commands) && All.Contains(TEXT("Startup 0/5/0/0.0")));
	};
	TestEqual(TEXT("The labels"), Join(P->GetLabelTexts()), FString(TEXT("Search, Title, Label, Pages, Notes, Location")));
	TestEqual(TEXT("The list: the file's pages in its order"), P->GetJournalRowIndexes(), TArray<int32>({0, 1, 2}));
	TestEqual(TEXT("A row's cells: #, Title, Label"), TextOf(P->GetJournalCells(1)[0]) + TEXT("|") + TextOf(P->GetJournalCells(1)[1]) + TEXT("|") + TextOf(P->GetJournalCells(1)[2]),
		FString(TEXT("2|Commands|cmd")));
	TestEqual(TEXT("The first page is selected; its fields show"), P->GetTitleField()->GetText().ToString() + TEXT("|") + P->GetNotesField()->GetText().ToString() + TEXT("|")
		+ P->GetLocationField()->GetText().ToString(), FString(TEXT("Notes|Soul-Imbued steel disc = right portal|None")));
	TestTrue(TEXT("The fields' limits are retail's"), P->GetTitleField()->GetMaxLength() == 32 && P->GetLabelField()->GetMaxLength() == 16
		&& P->GetLocationField()->GetMaxLength() == 16 && P->GetNotesField()->GetMaxLength() == 2048);

	// Select, then edit each field: saved at once (retail writes on every change), the limit kept, retail's journal told.
	P->GetJournalRow(2)->Click();
	TestEqual(TEXT("A click selects"), PersonalUIQuests::JournalSelected(), 2);
	P->Tick(FGeometry(), 0.0, 0.f);
	TestEqual(TEXT("The fields follow"), P->GetTitleField()->GetText().ToString(), FString(TEXT("Startup")));
	const int32 W0 = F.Written;
	PersonalUIQuests::EditJournal(EPersonalUIJournalField::Title, TEXT("A title much longer than thirty-two characters"), TEXT("test"));
	TestEqual(TEXT("Saved as typed, cut at 32"), ReadFile(F.JournalFile)[2].Title, FString(TEXT("A title much longer than thirty-")));
	TestEqual(TEXT("Retail's journal reads the file again after the write"), F.Written, W0 + 1);
	PersonalUIQuests::EditJournal(EPersonalUIJournalField::Label, TEXT("label-of-twenty-chars"), TEXT("test"));
	PersonalUIQuests::EditJournal(EPersonalUIJournalField::Notes, TEXT("Line one\nLine two"), TEXT("test"));
	PersonalUIQuests::EditJournal(EPersonalUIJournalField::Location, TEXT("12.3N 45.6E"), TEXT("test"));
	const FPersonalUIJournalPage Edited = ReadFile(F.JournalFile)[2];
	TestEqual(TEXT("Label cut at 16; notes and location kept"), Edited.Label + TEXT("|") + Edited.Notes + TEXT("|") + Edited.Location,
		FString(TEXT("label-of-twenty-|Line one\nLine two|12.3N 45.6E")));
	PersonalUIQuests::EditJournal(EPersonalUIJournalField::Title, TEXT("Startup"), TEXT("test"));
	PersonalUIQuests::EditJournal(EPersonalUIJournalField::Label, TEXT(""), TEXT("test"));
	TimerKept(TEXT("Typing"));

	// Search as typed: title, notes or label, ignoring case; the selection moves to the first shown; Reset clears both.
	PersonalUIQuests::SetJournalSearch(TEXT("CMD"), TEXT("test"));
	P->Tick(FGeometry(), 0.0, 0.f);
	TestEqual(TEXT("Search as typed: the label"), P->GetJournalRowIndexes(), TArray<int32>{1});
	TestEqual(TEXT("The selection moves to the first shown"), PersonalUIQuests::JournalSelected(), 1);
	PersonalUIQuests::SetJournalSearch(TEXT("portal"), TEXT("test"));
	P->Tick(FGeometry(), 0.0, 0.f);
	TestEqual(TEXT("Search as typed: the notes"), P->GetJournalRowIndexes(), TArray<int32>{0});
	PersonalUIQuests::SetJournalSearch(TEXT("Holtburg"), TEXT("test"));
	P->Tick(FGeometry(), 0.0, 0.f);
	TestEqual(TEXT("Search: not the location"), P->GetJournalRowIndexes().Num(), 0);
	TimerKept(TEXT("Search"));
	P->GetResetButton()->Click();
	P->Tick(FGeometry(), 0.0, 0.f);
	TestTrue(TEXT("Reset: the field and the filter are cleared"), P->GetSearchField()->GetText().IsEmpty() && P->GetJournalRowIndexes().Num() == 3
		&& PersonalUIQuests::JournalSearch().IsEmpty());

	// New: an empty page at the end, selected; retail's empty timer.
	PersonalUIQuests::SetJournalSearch(TEXT("cmd"), TEXT("test"));
	P->GetNewButton()->Click();
	P->Tick(FGeometry(), 0.0, 0.f);
	TArray<FPersonalUIJournalPage> Now = ReadFile(F.JournalFile);
	TestTrue(TEXT("New: a fourth page, empty, its timer empty, selected and shown (the search cleared)"), Now.Num() == 4 && Now[3] == FPersonalUIJournalPage()
		&& PersonalUIQuests::JournalSelected() == 3 && P->GetJournalRowIndexes().Num() == 4);
	TimerKept(TEXT("New"));

	// The gems: not available at the ends; they move the selected page in the file's order, which renumbers the pages.
	P->GetJournalRow(0)->Click();
	P->Tick(FGeometry(), 0.0, 0.f);
	TestFalse(TEXT("Move Page Up: not available on the first page"), P->GetUpGem()->CanAct());
	TestTrue(TEXT("Move Page Down: available"), P->GetDownGem()->CanAct());
	P->GetDownGem()->Click();
	P->Tick(FGeometry(), 0.0, 0.f);
	Now = ReadFile(F.JournalFile);
	TestEqual(TEXT("Move Page Down: the file's order"), Titles(Now), FString(TEXT("Commands, Notes, Startup, ")));
	TestEqual(TEXT("The page moved stays selected (now #2)"), PersonalUIQuests::JournalSelected(), 1);
	TestEqual(TEXT("The list renumbers: #1 is Commands"), TextOf(P->GetJournalCells(0)[0]) + TEXT(" ") + TextOf(P->GetJournalCells(0)[1]), FString(TEXT("1 Commands")));
	P->Tick(FGeometry(), 0.0, 0.f);
	P->GetUpGem()->Click();
	TestEqual(TEXT("Move Page Up: back"), Titles(ReadFile(F.JournalFile)), FString(TEXT("Notes, Commands, Startup, ")));
	P->GetJournalRow(3)->Click();
	P->Tick(FGeometry(), 0.0, 0.f);
	TestFalse(TEXT("Move Page Down: not available on the last page"), P->GetDownGem()->CanAct());
	TimerKept(TEXT("Move"));

	// Record: the character's place in Location, in retail's Add form.
	P->GetJournalRow(0)->Click();
	P->GetRecordButton()->Click();
	TestEqual(TEXT("Record: retail's form"), ReadFile(F.JournalFile)[0].Location, PersonalUIQuestsModel::RecordText(F.Cell, F.Where));
	TimerKept(TEXT("Record"));

	// Delete asks first: Delete Page, Delete <page title>?, Cancel then Delete.
	P->GetJournalRow(2)->Click();
	F.Asked.Reset();
	P->GetDeleteButton()->Click();
	if (TestEqual(TEXT("Delete asks"), F.Asked.Num(), 1))
	{
		const FPersonalUIConfirmForm& Q = F.Asked[0];
		TestEqual(TEXT("The question"), Q.Title + TEXT(" | ") + Q.Text + TEXT(" | ") + Join(Q.Buttons), FString(TEXT("Delete Page | Delete <Name>Startup</>? | Cancel, Delete")));
	}
	F.Reply(TEXT("Cancel"));
	TestEqual(TEXT("Cancel: nothing deleted"), ReadFile(F.JournalFile).Num(), 4);
	P->GetDeleteButton()->Click();
	F.Reply(TEXT("Delete"));
	TestEqual(TEXT("Delete: the page is gone"), Titles(ReadFile(F.JournalFile)), FString(TEXT("Notes, Commands, ")));
	TestEqual(TEXT("Delete: the timer's data of the other pages kept"), Timers(ReadFile(F.JournalFile)).Contains(Commands), true);
	// The last page: one blank page stays (retail's).
	for (int32 I = 0; I < 3; ++I)
	{
		P->Tick(FGeometry(), 0.0, 0.f);
		P->GetDeleteButton()->Click();
		F.Reply(TEXT("Delete"));
	}
	Now = ReadFile(F.JournalFile);
	TestTrue(TEXT("Deleting the last page leaves one blank page"), Now.Num() == 1 && Now[0] == FPersonalUIJournalPage());

	// A file written elsewhere (retail's journal with the new interface off) is read again.
	WriteFile(F.JournalFile, StartPages());
	IFileManager::Get().SetTimeStamp(*F.JournalFile, FDateTime::UtcNow() + FTimespan::FromSeconds(30.0));
	TestTrue(TEXT("A newer file is read again"), PersonalUIQuests::LoadJournal() && PersonalUIQuests::JournalPages().Num() == 3);

	// Keys typed in a field go to it, not to the game; the typing is saved.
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
		const TSharedRef<SPersonalUIQuestsPage> Typed = PersonalUIQuests::MakePage(TEXT("TypingTest"), EPersonalUIQuestsPage::Journal);
		const TSharedRef<SWindow> Window = SNew(SWindow).ClientSize(FVector2D(1200.0, 900.0))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(50.f)[Viewport]]
				+ SVerticalBox::Slot().AutoHeight()[Typed]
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
		TestEqual(TEXT("Typing: the game gets keys before"), Game->Keys, 1);
		PersonalUIQuests::SelectJournalPage(1, TEXT("test"));
		PersonalUIQuests::EditJournal(EPersonalUIJournalField::Label, TEXT(""), TEXT("test"));
		Typed->Tick(FGeometry(), 0.0, 0.f);
		Typed->GetLabelField()->BeginEditing();
		TestTrue(TEXT("Typing: the game's text check sees the field"), ACEInputBindings::IsTextEntryFocused());
		Type(TEXT("wasdwasdwasdwasdwasd"));
		TestEqual(TEXT("Typing: none of the keys reach the game"), Game->Keys, 1);
		TestEqual(TEXT("Typing: saved as typed, stopped at 16"), ReadFile(F.JournalFile)[1].Label, FString(TEXT("wasdwasdwasdwasd")));
		TimerKept(TEXT("Typing in a field"));
		Typed->GetNotesField()->BeginEditing();
		Type(TEXT("wasd"));
		Key(EKeys::Escape);
		TestEqual(TEXT("Typing in Notes: none of the keys reach the game"), Game->Keys, 1);
		TestTrue(TEXT("Typing in Notes: saved"), ReadFile(F.JournalFile)[1].Notes.Contains(TEXT("wasd")));
	}
	else
	{
		AddInfo(TEXT("No Slate application: the typing checks were skipped."));
	}
	return true;
}

// The Books page: the dropdown from carried books in several packs, a book read, a book written in (each save moment, only when
// changed; New Page and its limit; Delete Page and its question; the page's limit; pages the player may and may not change or
// delete), a book that is not carried, no books.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIQuestsBooksTest, "ACE.Personal.UI.Quests.Books",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIQuestsBooksTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIQuestsTests;
	FQuestsFixture F(TEXT("Books"));
	// The dropdown's books: every book and note in every pack (the main pack, then the side packs), by name; other items left out.
	auto Obj = [](int32 Guid, const TCHAR* Name, int32 Flags)
	{
		FACEWorldObject O;
		O.Guid = Guid;
		O.Name = Name;
		O.ObjectDescriptionFlags = Flags;
		return O;
	};
	const TArray<FPersonalUIBookItem> FromPacks = PersonalUIQuests::BooksFromPacks({{Obj(1001, TEXT("A Fetid Muck-covered Note"), 0x100), Obj(1, TEXT("Sword"), 0x10)},
		{Obj(1002, TEXT("Blank Book"), 0x110)}, {}, {Obj(2, TEXT("Peas"), 0), Obj(1003, TEXT("Tome"), 0x100)}});
	TArray<FString> BookNames;
	for (const FPersonalUIBookItem& B : FromPacks)
	{
		BookNames.Add(B.Name);
	}
	TestEqual(TEXT("Books and notes from every pack, in pack order"), Join(BookNames), FString(TEXT("A Fetid Muck-covered Note, Blank Book, Tome")));

	FPersonalUIQuestsSnapshot S;
	S.bValid = true;
	S.Books = {BookItem(1001, TEXT("A Fetid Muck-covered Note")), BookItem(1002, TEXT("Blank Book")), BookItem(1003, TEXT("Tome"))};
	PersonalUIQuests::SetSnapshotForTests(&S);
	const FString Id = Open(EPersonalUIQuestsPage::Books);
	TSharedPtr<SPersonalUIQuestsPage> P = PageOf(Id);
	if (!TestTrue(TEXT("The Books page"), P.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("The labels"), Join(P->GetLabelTexts()), FString(TEXT("Book, Page")));
	TestEqual(TEXT("The Book dropdown lists the carried books"), Join(P->GetBookSelect()->GetOptions()), FString(TEXT("A Fetid Muck-covered Note, Blank Book, Tome")));
	PersonalUIQuests::Tick(0.f);
	TestEqual(TEXT("With no book open, the page asks the server for the first carried book"), F.Opened, TArray<int32>{1001});

	// A book to read: the reading form.
	F.OpenBook(MakeBook(1001, 1, 1000, {{TEXT("(The words on the pages are indecipherable.)"), 0}}));
	TestFalse(TEXT("Reading form: a book the player cannot add to or write in"), P->IsWritingForm());
	TestEqual(TEXT("Page: Page 1 of 1"), P->GetPageSelect()->GetSelectedText(), FString(TEXT("Page 1 of 1")));
	TestEqual(TEXT("Author: Unknown"), TextOf(P->GetAuthorValue()), FString(TEXT("Unknown")));
	TestEqual(TEXT("The page's text"), FString::Join(P->GetReadLines(), TEXT(" ")), FString(TEXT("(The words on the pages are indecipherable.)")));
	TestEqual(TEXT("The open book is selected in the dropdown"), P->GetBookSelect()->GetSelectedText(), FString(TEXT("A Fetid Muck-covered Note")));
	TestFalse(TEXT("A short page: no bar"), P->GetReadBox() && P->GetReadBox()->IsNeeded());

	// The Author line: the label and the name side by side inside the 200 css px row (8 in, 8 apart), never over each other; a name
	// too long for the room is cut with an ellipsis and shows whole in its tooltip.
	{
		const int32 TStep = PersonalUIScale::Step();
		PersonalUIFonts::FSpec Bold = PersonalUIFonts::Body();
		Bold.bBold = true;
		const int32 Pad = PersonalUISizes::CssPx(8.f, TStep);
		const int32 LabelW = PersonalUIText::DrawnWidthPx(TEXT("Author"), PersonalUIFonts::Font(PersonalUIFonts::Body()), TStep);
		auto Fits = [&](const FString& Name)
		{
			return 3 * Pad + LabelW + PersonalUIText::DrawnWidthPx(Name, PersonalUIFonts::Font(Bold), TStep) <= PersonalUISizes::CssPx(200.f, TStep);
		};
		TestTrue(TEXT("Author line, no author: Unknown whole beside the label, no tooltip"), P->GetAuthorShown() == TEXT("Unknown") && Fits(P->GetAuthorShown())
			&& P->GetAuthorTip().IsEmpty() && !P->ShowAuthorTip(FVector2D::ZeroVector));
		F.OpenBook(MakeBook(1001, 1, 1000, {{TEXT("A page."), OtherGuid}}));
		TestTrue(TEXT("Author line, a normal author: the name whole, no tooltip"), P->GetAuthorShown() == TEXT("Someone Else") && Fits(P->GetAuthorShown())
			&& P->GetAuthorTip().IsEmpty() && !P->ShowAuthorTip(FVector2D::ZeroVector));
		const FString Long = TEXT("Unknown; this cannot be translated by any scholar in Dereth");
		FACEBookInfo Unreadable = MakeBook(1001, 1, 1000, {{FString(), OtherGuid}});
		Unreadable.PageAuthors[0].Name = Long;
		Unreadable.PageTextIncluded[0] = false;
		F.OpenBook(Unreadable);
		const FString Cut = P->GetAuthorShown();
		TestTrue(TEXT("Author line, a long author on a page that cannot be read: cut with an ellipsis inside the row"), Cut.EndsWith(TEXT("\x2026")) && Cut.Len() > 1
			&& Long.StartsWith(Cut.LeftChop(1)) && Fits(Cut));
		TestEqual(TEXT("Author line, a long author: the tooltip is the whole name"), P->GetAuthorTip(), Long);
		TestTrue(TEXT("Author line, a long author: the tooltip opens"), P->ShowAuthorTip(FVector2D(100.0, 100.0)) && P->GetAuthorTipAnchor() && P->GetAuthorTipAnchor()->IsOpen());
		if (P->GetAuthorTipAnchor())
		{
			P->GetAuthorTipAnchor()->Close();
		}
		F.OpenBook(MakeBook(1001, 1, 1000, {{TEXT("(The words on the pages are indecipherable.)"), 0}}));
	}

	// A book to write in: two pages (the player's, another's), room for a third, 40 characters a page.
	const int32 Sent0 = FPersonalNewInterface::BookWritesSentForTests();
	F.OpenBook(MakeBook(1002, 3, 40, {{TEXT("My page"), PlayerGuid}, {TEXT("Their page"), OtherGuid}}));
	PersonalUIQuests::Tick(0.f);
	TestTrue(TEXT("Writing form"), P->IsWritingForm() && P->GetBookArea().IsValid());
	TestEqual(TEXT("Page: Page 1 of 2"), P->GetPageSelect()->GetSelectedText(), FString(TEXT("Page 1 of 2")));
	TestEqual(TEXT("The text area shows the page"), P->GetBookArea()->GetText().ToString(), FString(TEXT("My page")));
	TestTrue(TEXT("The player's page: the text area can be changed; Delete Page and New Page available"), !P->GetBookArea()->IsReadOnly()
		&& P->GetDeletePageButton()->CanAct() && P->GetNewPageButton()->CanAct());
	TestEqual(TEXT("The page's limit: typing stops at 40"), P->GetBookArea()->GetMaxLength(), 40);
	TestEqual(TEXT("Author: the page's"), TextOf(P->GetAuthorValue()), FString(TEXT("Gvbz")));
	// Typing keeps the text on the client; nothing is sent.
	TestTrue(TEXT("Typing"), PersonalUIQuests::TypeBookText(TEXT("My page, longer"), TEXT("test")));
	TestEqual(TEXT("Typing sends nothing"), FPersonalNewInterface::BookWritesSentForTests(), Sent0);
	PersonalUIQuests::TypeBookText(TEXT("0123456789012345678901234567890123456789MORE"), TEXT("test"));
	TestEqual(TEXT("Past the page's limit the text is cut (the server never checks it)"), F.Session->GetBookPageText(), FString(TEXT("0123456789012345678901234567890123456789")));
	// Save moment 1: the text area loses the keyboard; only a change.
	PersonalUIQuests::TypeBookText(TEXT("My page, changed"), TEXT("test"));
	TestTrue(TEXT("The text area lost the keyboard: sent"), PersonalUIQuests::SaveBookText(TEXT("test")));
	TestEqual(TEXT("A change of the shown page, which stays"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session), FString(TEXT("modify 0 'My page, changed' then 0")));
	FPersonalNewInterface::AnswerBookWriteForTests(*F.Session, true);
	PersonalUIQuests::ReadNow();
	TestTrue(TEXT("Kept by the server; still on page 1"), F.Session->GetBookInfo().Pages[0] == TEXT("My page, changed") && F.Session->GetBookInfo().CurrentPage == 0);
	const int32 Sent1 = FPersonalNewInterface::BookWritesSentForTests();
	TestFalse(TEXT("Not changed: nothing sent"), PersonalUIQuests::SaveBookText(TEXT("test")) || FPersonalNewInterface::BookWritesSentForTests() != Sent1);
	// A blank page of the player's is sent as a change, not deleted (Delete Page does that, after its question).
	PersonalUIQuests::TypeBookText(TEXT(""), TEXT("test"));
	PersonalUIQuests::SaveBookText(TEXT("test"));
	TestEqual(TEXT("A blank page: a change, not a delete"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session), FString(TEXT("modify 0 '' then 0")));
	FPersonalNewInterface::AnswerBookWriteForTests(*F.Session, true);
	PersonalUIQuests::TypeBookText(TEXT("My page"), TEXT("test"));
	PersonalUIQuests::SaveBookText(TEXT("test"));
	FPersonalNewInterface::AnswerBookWriteForTests(*F.Session, true);
	// Save moment 2: the page switched.
	PersonalUIQuests::TypeBookText(TEXT("My page, before turning"), TEXT("test"));
	P->GetPageSelect()->Pick(1);
	TestEqual(TEXT("The page switched: the page sent first"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session), FString(TEXT("modify 0 'My page, before turning' then 1")));
	FPersonalNewInterface::AnswerBookWriteForTests(*F.Session, true);
	PersonalUIQuests::ReadNow();
	P->Tick(FGeometry(), 0.0, 0.f);
	TestEqual(TEXT("Then page 2 shows"), P->GetPageSelect()->GetSelectedText(), FString(TEXT("Page 2 of 2")));
	// Another's page: read-only, no Delete Page, nothing can be sent.
	TestTrue(TEXT("Another's page: read-only"), P->GetBookArea()->IsReadOnly() && P->GetBookArea()->GetText().ToString() == TEXT("Their page"));
	TestFalse(TEXT("Another's page: Delete Page not available"), P->GetDeletePageButton()->CanAct());
	const int32 Sent2 = FPersonalNewInterface::BookWritesSentForTests();
	TestFalse(TEXT("Another's page: typing is refused"), PersonalUIQuests::TypeBookText(TEXT("Overwrite"), TEXT("test")));
	TestFalse(TEXT("Another's page: no change is sent (the server would answer success and keep nothing)"), PersonalUIQuests::SaveBookText(TEXT("test"))
		|| FPersonalNewInterface::BookWritesSentForTests() != Sent2);
	TestFalse(TEXT("Another's page: Delete Page cannot be asked"), PersonalUIQuests::AskDeleteBookPage(TEXT("test")));
	// A click right after typing (the text area lost the keyboard first, so the page is being sent): it waits for the server's
	// answer, then runs (New Page, a page switch).
	F.OpenBook(MakeBook(1002, 3, 40, {{TEXT("One"), PlayerGuid}, {TEXT("Two"), PlayerGuid}}));
	PersonalUIQuests::TypeBookText(TEXT("One, typed"), TEXT("test"));
	PersonalUIQuests::SaveBookText(TEXT("test"));
	const int32 Q0 = FPersonalNewInterface::BookWritesSentForTests();
	TestTrue(TEXT("New Page right after typing: taken"), PersonalUIQuests::AddBookPage(TEXT("test")));
	TestEqual(TEXT("New Page right after typing: it waits for the server's answer"), FPersonalNewInterface::BookWritesSentForTests(), Q0);
	FPersonalNewInterface::AnswerBookWriteForTests(*F.Session, true);
	PersonalUIQuests::Tick(0.f);
	TestEqual(TEXT("New Page right after typing: then the add"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session), FString(TEXT("add 2")));
	FPersonalNewInterface::AnswerBookWriteForTests(*F.Session, true);
	PersonalUIQuests::TypeBookText(TEXT("Three, typed"), TEXT("test"));
	PersonalUIQuests::SaveBookText(TEXT("test"));
	PersonalUIQuests::SelectBookPage(0, TEXT("test"));
	TestEqual(TEXT("A page switch right after typing: the page is being sent"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session), FString(TEXT("modify 2 'Three, typed' then 2")));
	FPersonalNewInterface::AnswerBookWriteForTests(*F.Session, true);
	PersonalUIQuests::Tick(0.f);
	TestEqual(TEXT("A page switch right after typing: then page 1 shows"), F.Session->GetBookInfo().CurrentPage, 0);
	// A book that ignores authors: every page can be changed and deleted.
	F.OpenBook(MakeBook(1002, 3, 40, {{TEXT("Shared"), OtherGuid}}, true));
	TestTrue(TEXT("A book that ignores authors: another's page can be changed and deleted"), !P->GetBookArea()->IsReadOnly() && P->GetDeletePageButton()->CanAct());
	// New Page: below the limit; not at it (the server gives no answer then).
	F.OpenBook(MakeBook(1002, 3, 40, {{TEXT("One"), PlayerGuid}, {TEXT("Two"), PlayerGuid}}));
	P->GetNewPageButton()->Click();
	TestEqual(TEXT("New Page: an add"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session), FString(TEXT("add 2")));
	FPersonalNewInterface::AnswerBookWriteForTests(*F.Session, true);
	PersonalUIQuests::ReadNow();
	P->Tick(FGeometry(), 0.0, 0.f);
	TestTrue(TEXT("The new page shows: Page 3 of 3"), P->GetPageSelect()->GetSelectedText() == TEXT("Page 3 of 3") && F.Session->GetBookInfo().NumPages == 3);
	const int32 Sent3 = FPersonalNewInterface::BookWritesSentForTests();
	TestFalse(TEXT("At the limit New Page is not available"), P->GetNewPageButton()->CanAct());
	TestFalse(TEXT("At the limit no add is sent"), PersonalUIQuests::AddBookPage(TEXT("test")) || FPersonalNewInterface::BookWritesSentForTests() != Sent3);
	// Delete Page asks first: Delete Page, Delete Page <n>?, Cancel then Delete.
	F.Asked.Reset();
	P->GetDeletePageButton()->Click();
	if (TestEqual(TEXT("Delete Page asks"), F.Asked.Num(), 1))
	{
		const FPersonalUIConfirmForm& Q = F.Asked[0];
		TestEqual(TEXT("The question"), Q.Title + TEXT(" | ") + Q.Text + TEXT(" | ") + Join(Q.Buttons), FString(TEXT("Delete Page | Delete <Name>Page 3</>? | Cancel, Delete")));
	}
	F.Reply(TEXT("Cancel"));
	TestTrue(TEXT("Cancel: nothing sent"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session).IsEmpty());
	P->GetDeletePageButton()->Click();
	F.Reply(TEXT("Delete"));
	TestEqual(TEXT("Delete: the shown page, then the one before"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session), FString(TEXT("delete 2 then 1")));
	FPersonalNewInterface::AnswerBookWriteForTests(*F.Session, true);
	PersonalUIQuests::ReadNow();
	TestTrue(TEXT("The page is gone; page 2 shows"), F.Session->GetBookInfo().NumPages == 2 && F.Session->GetBookInfo().CurrentPage == 1);
	// Save moment 3: the book switched.
	PersonalUIQuests::TypeBookText(TEXT("Two, before switching"), TEXT("test"));
	P->Tick(FGeometry(), 0.0, 0.f);
	F.Opened.Reset();
	PersonalUIQuests::SelectBook(1003, TEXT("test"));
	TestEqual(TEXT("The book switched: the page sent first"), FPersonalNewInterface::LastBookWriteForTests(), FString(TEXT("modify 1 'Two, before switching' then -1")));
	TestEqual(TEXT("The other book is asked for"), F.Opened, TArray<int32>{1003});
	// Save moments 4 to 6: the page left, the section left, the window closed: the changed page is sent and the book closes.
	P.Reset();
	FString WindowId = Id;
	for (const TCHAR* Leave : {TEXT("the page left"), TEXT("the section left"), TEXT("the window closed")})
	{
		if (!PersonalUIMenu::IsOpen(WindowId))
		{
			WindowId = Open(EPersonalUIQuestsPage::Books);
		}
		PersonalUIMenu::Show(WindowId, Section(), int32(EPersonalUIQuestsPage::Books), TEXT("test"));
		F.OpenBook(MakeBook(1002, 3, 40, {{TEXT("One"), PlayerGuid}}));
		PersonalUIQuests::Tick(0.f);
		PersonalUIQuests::TypeBookText(FString::Printf(TEXT("One, %s"), Leave), TEXT("test"));
		const int32 Before = FPersonalNewInterface::BookWritesSentForTests();
		if (FString(Leave) == TEXT("the page left"))
		{
			PersonalUIMenu::Show(WindowId, Section(), int32(EPersonalUIQuestsPage::Journal), TEXT("test"));
		}
		else if (FString(Leave) == TEXT("the section left"))
		{
			PersonalUIMenu::Show(WindowId, PersonalUIMenu::FindSection(TEXT("Community")), INDEX_NONE, TEXT("test"));
		}
		else
		{
			PersonalUIMenu::Close(WindowId, TEXT("test"));
		}
		PersonalUIQuests::Tick(0.f);
		TestTrue(FString::Printf(TEXT("%s: the changed page is sent (%s)"), Leave, *FPersonalNewInterface::LastBookWriteForTests()),
			FPersonalNewInterface::BookWritesSentForTests() == Before + 1 && FPersonalNewInterface::LastBookWriteForTests() == FString::Printf(TEXT("modify 0 'One, %s' then -1"), Leave));
		TestFalse(FString::Printf(TEXT("%s: the book is closed on the client"), Leave), F.Session->GetBookInfo().bOpen);
	}
	// Leaving with nothing changed sends nothing.
	WindowId = Open(EPersonalUIQuestsPage::Books);
	F.OpenBook(MakeBook(1002, 3, 40, {{TEXT("One"), PlayerGuid}}));
	PersonalUIQuests::Tick(0.f);
	const int32 Quiet = FPersonalNewInterface::BookWritesSentForTests();
	PersonalUIMenu::Close(WindowId, TEXT("test"));
	PersonalUIQuests::Tick(0.f);
	TestEqual(TEXT("Leaving unchanged: nothing sent"), FPersonalNewInterface::BookWritesSentForTests(), Quiet);

	// A book that is not carried (a stuck book in the world): in the dropdown while it is open, the reading form; gone after it closes.
	WindowId = Open(EPersonalUIQuestsPage::Books);
	P = PageOf(WindowId);
	F.OpenBook(MakeBook(2001, 4, 1000, {{TEXT("Words on a plaque"), PlayerGuid}}));
	PersonalUIQuests::Tick(0.f);
	TestTrue(TEXT("Not carried: in the dropdown while it is open"), P && P->GetBookIds().Contains(2001) && P->GetBookSelect()->GetSelectedText() == TEXT("Book"));
	TestFalse(TEXT("Not carried: the reading form (the server writes only carried books)"), P && P->IsWritingForm());
	P.Reset();
	PersonalUIMenu::Close(WindowId, TEXT("test"));
	PersonalUIQuests::Tick(0.f);
	PersonalUIQuests::ReadNow();
	TestFalse(TEXT("Closed: gone from the dropdown"), PersonalUIQuests::Current().FindBook(2001) != nullptr);

	// No books: the dropdowns are empty and not available, the box is empty.
	FPersonalUIQuestsSnapshot None;
	None.bValid = true;
	PersonalUIQuests::SetSnapshotForTests(&None);
	WindowId = Open(EPersonalUIQuestsPage::Books);
	P = PageOf(WindowId);
	TestTrue(TEXT("No books: the dropdowns empty and not available"), P && P->GetBookSelect()->GetOptions().Num() == 0 && !P->GetBookSelect()->IsEnabled()
		&& P->GetPageSelect()->GetOptions().Num() == 0 && !P->GetPageSelect()->IsEnabled());
	TestTrue(TEXT("No books: the box is empty"), P && !P->IsWritingForm() && P->GetReadLines().Num() == 0);
	F.Opened.Reset();
	PersonalUIQuests::Tick(0.f);
	TestEqual(TEXT("No books: nothing asked for"), F.Opened.Num(), 0);
	return true;
}

// Retail's Quests panel and book window with the new interface on and off; retail's journal reads the file again after a write.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIQuestsTakeoverTest, "ACE.Personal.UI.Quests.Takeover",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIQuestsTakeoverTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIQuestsTests;
	FQuestsFixture F(TEXT("Takeover"));
	FPersonalUIQuestsSnapshot S = MakeContracts();
	S.Books = {BookItem(1002, TEXT("Blank Book"))};
	PersonalUIQuests::SetSnapshotForTests(&S);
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
	const bool bWasActive = FPersonalNewInterface::IsActive();
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); Binder->Shutdown(); Canvas->SetGameplayBinder(nullptr); Manager->Shutdown(); Dat->Deinitialize(); };
	auto Visible = [&](const TCHAR* Name)
	{
		const TSharedPtr<FACEUIElement> Element = Manager->FindElementByName(Name);
		return Element.IsValid() && Element->bVisible;
	};
	const TCHAR* Panel = TEXT("RootGameplay_FloatyPanel_Field");
	const TCHAR* Quests = TEXT("QuestManagementPanel_Field");
	const TCHAR* BookPanel = TEXT("BookPanel_Field");
	auto FrontShows = [&](EPersonalUIQuestsPage Page)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		return !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == Section() && PersonalUIMenu::PageOf(Front) == int32(Page);
	};

	PersonalUIMenu::RegisterKeys();
	FPersonalNewInterface::SetActive(true);
	TestEqual(TEXT("nine retail pages taken over: the inventory, the skill panel, Character Information, the spell panel, the Quests panel, the book window, (stage E4) the social panel, (stage E5) the options panel, (map build 2) the World panel"),
		FPersonalNewInterface::NumTakeovers(), 9);
	struct FCase { const TCHAR* Tab; EPersonalUIQuestsPage Page; };
	for (const FCase& C : {FCase{TEXT(""), EPersonalUIQuestsPage::Contracts}, FCase{TEXT("ContractsPage"), EPersonalUIQuestsPage::Contracts},
		FCase{TEXT("JournalPage"), EPersonalUIQuestsPage::Journal}, FCase{TEXT("PageListPage"), EPersonalUIQuestsPage::Journal}})
	{
		// The keys (ToggleGameplayPanel with the tab; Contract journal: none).
		Binder->ToggleGameplayPanel(Quests, C.Tab);
		TestFalse(FString::Printf(TEXT("'%s': the retail panel stays closed"), C.Tab), Visible(Panel) && Visible(Quests));
		TestTrue(FString::Printf(TEXT("'%s': the new page shows"), C.Tab), FrontShows(C.Page));
		Binder->ToggleGameplayPanel(Quests, C.Tab);
		TestTrue(FString::Printf(TEXT("'%s' again: it closes"), C.Tab), PersonalUIMenu::OpenWindows().Num() == 0);
	}
	// The toolbar's quill (ShowPanelPage, no tab): Contracts; a window on the section comes to the front and keeps its page.
	Binder->OpenGameplayPanel(Quests);
	TestTrue(TEXT("the toolbar's quill: Contracts"), FrontShows(EPersonalUIQuestsPage::Contracts) && !(Visible(Panel) && Visible(Quests)));
	PersonalUIMenu::OnPageTab(PersonalUIMenu::FrontWindow(), int32(EPersonalUIQuestsPage::Journal));
	Binder->OpenGameplayPanel(Quests);
	TestTrue(TEXT("the toolbar's quill with the section open: it stays on its page"), FrontShows(EPersonalUIQuestsPage::Journal) && PersonalUIMenu::OpenWindows().Num() == 1);
	PersonalUIMenu::CloseAll(TEXT("test"));
	// The book window: a book the server opened (one used from a pack) shows on Books; retail's book window stays closed.
	FPersonalNewInterface::SetBookForTests(*F.Session, PlayerGuid, MakeBook(1002, 3, 40, {{TEXT("One"), PlayerGuid}}));
	Binder->OpenGameplayPanel(BookPanel);
	PersonalUIQuests::Tick(0.f);
	TestTrue(TEXT("a book opened: Books shows it"), FrontShows(EPersonalUIQuestsPage::Books) && PersonalUIQuests::ShownBook() == 1002);
	TestFalse(TEXT("a book opened: retail's book window stays closed"), Visible(Panel) && Visible(BookPanel));
	PersonalUIMenu::OnPageTab(PersonalUIMenu::FrontWindow(), int32(EPersonalUIQuestsPage::Contracts));
	PersonalUIQuests::Tick(0.f);
	TestFalse(TEXT("the page left: the book is closed"), F.Session->GetBookInfo().bOpen);
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUIQuests::Tick(0.f);

	// Retail's journal reads the file again after the new page writes it (the same file).
	const FString Root = JournalDir(TEXT("TakeoverRetail"));
	FPersonalNewInterface::SetRetailJournalRootForTests(Binder, Root);
	F.JournalFile = Root / PersonalUIQuestsModel::JournalFileName(Client->GetServerName(), Client->GetPlayerGuid());
	WriteFile(F.JournalFile, StartPages());
	F.OnWritten = [Binder] { FPersonalNewInterface::ReloadRetailJournal(Binder); };
	FPersonalNewInterface::SetActive(false);
	Binder->ToggleGameplayPanel(Quests, TEXT("PageListPage"));
	TestEqual(TEXT("new interface off: retail's journal reads the file"), Join(FPersonalNewInterface::RetailJournalTitlesForTests(Binder)), FString(TEXT("Notes, Commands, Startup")));
	Binder->ToggleGameplayPanel(Quests, TEXT("PageListPage"));
	FPersonalNewInterface::SetActive(true);
	const FString J = Open(EPersonalUIQuestsPage::Journal);
	PersonalUIQuests::EditJournal(EPersonalUIJournalField::Title, TEXT("Written by the new page"), TEXT("test"));
	TestTrue(TEXT("after the new page's write: retail's journal will read the file again"), FPersonalNewInterface::WillRetailJournalReload(Binder));
	PersonalUIMenu::Close(J, TEXT("test"));
	FPersonalNewInterface::SetActive(false);
	Binder->ToggleGameplayPanel(Quests, TEXT("PageListPage"));
	TestEqual(TEXT("retail's journal shows the new page's write"), Join(FPersonalNewInterface::RetailJournalTitlesForTests(Binder)),
		FString(TEXT("Written by the new page, Commands, Startup")));
	Binder->ToggleGameplayPanel(Quests, TEXT("PageListPage"));

	// With the new interface off: retail's panel and book window as before.
	Binder->ToggleGameplayPanel(Quests, TEXT("ContractsPage"));
	TestTrue(TEXT("new interface off: the retail Quests panel opens"), Visible(Panel) && Visible(Quests));
	TestEqual(TEXT("new interface off: no main menu window"), PersonalUIMenu::OpenWindows().Num(), 0);
	Binder->ToggleGameplayPanel(Quests, TEXT("ContractsPage"));
	TestFalse(TEXT("new interface off: and closes"), Visible(Panel));
	Binder->OpenGameplayPanel(BookPanel);
	TestTrue(TEXT("new interface off: retail's book window opens"), Visible(Panel) && Visible(BookPanel) && PersonalUIMenu::OpenWindows().Num() == 0);
	PersonalUIMenu::UnregisterKeys();
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pictures (-RenderOffscreen)

namespace PersonalUIQuestsTests
{
	/** The first row in an area with light ink (a text's first line's top). */
	int32 FirstInkRow(const FPicture& P, const FIntRect& Area)
	{
		for (int32 Y = FMath::Max(0, Area.Min.Y); Y < FMath::Min(P.H, Area.Max.Y); ++Y)
		{
			for (int32 X = FMath::Max(0, Area.Min.X); X < FMath::Min(P.W, Area.Max.X); ++X)
			{
				if (P.Luma(X, Y) > 100.f)
				{
					return Y;
				}
			}
		}
		return INDEX_NONE;
	}

	/** The page laid out as a reference (quests_rects.json at 100%): its contracts, journal pages or book, with their texts. */
	void FromReference(FQuestsFixture& F, const FString& Name, const TSharedPtr<FJsonObject>& Page, FPersonalUIQuestsSnapshot& Out)
	{
		Out = FPersonalUIQuestsSnapshot();
		Out.bValid = true;
		FPersonalNewInterface::SetBookForTests(*F.Session, PlayerGuid, FACEBookInfo());
		if (Name == TEXT("Quests_Contracts"))
		{
			int32 Id = 100;
			for (const TSharedPtr<FJsonObject>& Row : Objects(Page, TEXT("table_rows")))
			{
				const TArray<TSharedPtr<FJsonValue>>& Cells = Row->GetArrayField(TEXT("cells"));
				FPersonalUIContract C;
				C.Id = ++Id;
				C.Name = Cells[0]->AsObject()->GetStringField(TEXT("text"));
				C.Status = Cells[1]->AsObject()->GetStringField(TEXT("text"));
				C.Tone = PersonalUIQuestsModel::Tone(C.Status, 0);
				C.SortStatus = C.Status;
				C.Contact = TEXT("-");
				C.ContactLocation = TEXT("-");
				C.QuestArea = TEXT("-");
				C.Timing = TEXT("Not Timed");
				Out.Contracts.Add(C);
			}
			if (Out.Contracts.Num())
			{
				FPersonalUIContract& First = Out.Contracts[0];
				for (const TSharedPtr<FJsonObject>& Row : Objects(Page, TEXT("stat_rows")))
				{
					const FString Label = Row->GetStringField(TEXT("label"));
					const FString Value = Row->GetArrayField(TEXT("values"))[0]->AsObject()->GetStringField(TEXT("text"));
					(Label == TEXT("Status") ? First.Status : Label == TEXT("Contact") ? First.Contact : Label == TEXT("Contact Location") ? First.ContactLocation
						: Label == TEXT("Quest Area") ? First.QuestArea : First.Timing) = Value;
				}
				const TArray<FRefText> Text = RefTexts(Page, TEXT("other_text"), TEXT("text"));
				First.Text = Text.Num() ? Text[0].Text : FString();
			}
		}
		else if (Name == TEXT("Quests_Journal"))
		{
			TArray<FPersonalUIJournalPage> Pages;
			for (const TSharedPtr<FJsonObject>& Row : Objects(Page, TEXT("table_rows")))
			{
				const TArray<TSharedPtr<FJsonValue>>& Cells = Row->GetArrayField(TEXT("cells"));
				FPersonalUIJournalPage P;
				P.Title = Cells[1]->AsObject()->GetStringField(TEXT("text"));
				P.Label = Cells[2]->AsObject()->GetStringField(TEXT("text"));
				P.Location = TEXT("None");
				Pages.Add(P);
			}
			if (Pages.Num())
			{
				Pages[0].Notes = TEXT("Soul-Imbued steel disc = right portal from hosh tent, in the first building on the right.\n\nTalk to GY person at night time for weapon imbue thing\n\nGet 30 colo coins for other weapon imbue");
			}
			WriteFile(F.JournalFile, Pages);
			IFileManager::Get().SetTimeStamp(*F.JournalFile, FDateTime::UtcNow() + FTimespan::FromSeconds(60.0));
		}
		else
		{
			const bool bWritable = Name == TEXT("Quests_BooksWritable");
			const TArray<FRefText> Drops = RefTexts(Page, TEXT("dropdowns"), TEXT("text"));
			const FString BookName = Drops.Num() ? Drops[0].Text : FString(TEXT("Book"));
			const int32 Guid = bWritable ? 1002 : 1001;
			Out.Books = {BookItem(Guid, *BookName)};
			FACEBookInfo Book;
			if (bWritable)
			{
				Book = MakeBook(Guid, 3, 1000, {{TEXT("The first page."), PlayerGuid},
					{TEXT("The road north of Holtburg forks at the old well. Take the left path past the ruined tower; the drudges there are weak.\n\nBring twenty healing kits and leave before dark."), PlayerGuid},
					{TEXT("The third page."), PlayerGuid}});
				Book.CurrentPage = 1;
				for (FACEBookPageAuthor& A : Book.PageAuthors)
				{
					A.Name = TEXT("Character Name");
				}
			}
			else
			{
				const TArray<FRefText> Text = RefTexts(Page, TEXT("other_text"), TEXT("text"));
				Book = MakeBook(Guid, 1, 1000, {{Text.Num() ? Text[0].Text : FString(), 0}});
			}
			FPersonalNewInterface::SetBookForTests(*F.Session, PlayerGuid, Book);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIQuestsPicturesTest, "ACE.Personal.UI.Quests.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIQuestsPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIQuestsTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FQuestsFixture F(TEXT("Pictures"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIControls::SetListInPlaceForTests(true);
	const FString Out = PictureDir() / TEXT("Quests");
	TSharedPtr<FJsonObject> Rects;
	{
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/quests_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/quests_rects.json) are not on this computer: pictures only."));
			Rects.Reset();
		}
	}
	const TSharedPtr<FJsonObject>* Ref100 = nullptr;
	if (!Rects || !Rects->TryGetObjectField(TEXT("100"), Ref100))
	{
		AddInfo(TEXT("No references: nothing to compare."));
		return true;
	}
	TArray<FString> Summary, Centering, Reported, BarShown;
	// 2026-11-28: the spacing rule and the table heads, per page and step.
	TArray<FString> SpacingLines = {TEXT("Picture | step | box | bottom | line")}, Heads = {TEXT("Table | step | the head's line | ground")};
	Summary.Add(TEXT("Picture | step | worst rect (px, piece) | pixels outside text, the fields' insides, icons and the scrollbar: mean, share > 24 | sizes"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	struct FShot
	{
		const TCHAR* Name;
		EPersonalUIQuestsPage Page;
	};
	const FShot Shots[] = {
		{TEXT("Quests_Contracts"), EPersonalUIQuestsPage::Contracts},
		{TEXT("Quests_Journal"), EPersonalUIQuestsPage::Journal},
		{TEXT("Quests_Books"), EPersonalUIQuestsPage::Books},
		{TEXT("Quests_BooksWritable"), EPersonalUIQuestsPage::Books},
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		Rects->TryGetObjectField(PersonalUIWholePicture::RectsKey(Step), StepObject);
		const FIntPoint Screen(Css(1200.f, Step), Css(1000.f, Step));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		const int32 M = Css(48.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		for (const FShot& Shot : Shots)
		{
			const TSharedPtr<FJsonObject>* Page100 = nullptr;
			const TSharedPtr<FJsonObject>* PageRef = nullptr;
			if (!(*Ref100)->TryGetObjectField(Shot.Name, Page100) || !StepObject || !(*StepObject)->TryGetObjectField(Shot.Name, PageRef))
			{
				AddInfo(At + TEXT(": no reference for ") + Shot.Name);
				continue;
			}
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIQuests::Tick(0.f);
			FPersonalUIQuestsSnapshot S;
			FromReference(F, Shot.Name, *Page100, S);
			PersonalUIQuests::SetSnapshotForTests(&S);
			for (int32 N = 1; N <= 4; ++N)
			{
				PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
			}
			const FString Id = PersonalUIMenu::OpenNew(Section(), int32(Shot.Page), FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
			PersonalUIQuests::Tick(0.f);
			Render(Root, Screen);
			TSharedPtr<SPersonalUIQuestsPage> P = PageOf(Id);
			if (!TestTrue(At + TEXT(": the page ") + Shot.Name, P.IsValid()))
			{
				continue;
			}
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const FIntRect WindowRect = D.Rect(Id);
			const FIntPoint Origin = WindowRect.Min - FIntPoint(M, M);
			const FPicture Client = Crop(Picture, FIntRect(Origin, WindowRect.Max + FIntPoint(M, M)));
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Shot.Name);
			SavePng(Base + TEXT(".png"), Client);
			auto Local = [&Origin](const FIntRect& R) { return FIntRect(R.Min - Origin, R.Max - Origin); };
			auto Of = [&](const TSharedPtr<SWidget>& W) { return Local(RectOf(W)); };
			// The made-up book's icon slot.
			TArray<FIntRect> MadeUp;
			if (P->GetBookSlot())
			{
				const FIntRect R = Of(P->GetBookSlot());
				MadeUp.Add(FIntRect(R.Min + FIntPoint(Css(2.f, Step), Css(2.f, Step)), R.Max - FIntPoint(Css(2.f, Step), Css(2.f, Step))));
			}
			if (PersonalUIWholePicture::Compared(Step))
			{
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Base, MadeUp);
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

			// The pieces' places.
			double Worst = 0.0;
			FString WorstPiece;
			auto Note = [&](const FString& Text, double Largest)
			{
				TestTrue(Text, Largest <= 2.0);
			};
			auto Check = [&](const FString& Piece, const FIntRect& C, const FRefRect& R)
			{
				const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - R.X), FMath::Abs(C.Min.Y - R.Y)), FMath::Max(FMath::Abs(C.Width() - R.W), FMath::Abs(C.Height() - R.H)));
				if (Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Piece;
				}
				Note(FString::Printf(TEXT("%s: %s %s within 2 px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, Shot.Name, *Piece, C.Min.X, C.Min.Y, C.Width(), C.Height(),
					R.X, R.Y, R.W, R.H), Largest);
			};
			auto CheckAt = [&](const FString& Piece, FVector2D C, FVector2D R)
			{
				const double Largest = FMath::Max(FMath::Abs(C.X - R.X), FMath::Abs(C.Y - R.Y));
				Note(FString::Printf(TEXT("%s: %s %s within 2 px (client %.1f,%.1f, reference %.2f,%.2f)"), *At, Shot.Name, *Piece, C.X, C.Y, R.X, R.Y), Largest);
			};
			const TSharedPtr<FJsonObject>& Ref = *PageRef;
			Check(TEXT("window"), Local(WindowRect), RefRects(Ref, TEXT("window"))[0]);
			Check(TEXT("body"), Of(PersonalUIMenu::FindWidget(Id)->GetPage()), RefRects(Ref, TEXT("body"))[0]);
			// 2026-11-27 (gvbz): the page's own rules, from the decisions (not the reference), within a pixel for rounding.
			const FIntPoint PageAt = Of(PersonalUIMenu::FindWidget(Id)->GetPage()).Min;
			auto Rule = [&](const FString& Text, int32 Client, int32 Expected)
			{
				TestTrue(FString::Printf(TEXT("%s: %s: %s (client %d, rule %d)"), *At, Shot.Name, *Text, Client, Expected), FMath::Abs(Client - Expected) <= 1);
			};
			// 2026-11-28 (gvbz): the spacing rule. The content area is the body less 16 css px on all four sides; a box that fills its
			// column ends exactly on the bottom line (the body's foot less 16 css px, rounded).
			const FIntRect PageRect = Of(PersonalUIMenu::FindWidget(Id)->GetPage());
			const FPersonalUIPageArea PageArea = FPersonalUIPageArea::ForBodyPx(PageRect.Size(), Step);
			const int32 LinePx = PageRect.Height() - Css(16.f, Step);
			auto OnLine = [&](const FString& What, const FIntRect& Box)
			{
				TestEqual(FString::Printf(TEXT("%s: %s: %s ends on the bottom line"), *At, Shot.Name, *What), Box.Max.Y - PageAt.Y, LinePx);
				SpacingLines.Add(FString::Printf(TEXT("%s | %d | %s | %d | %d"), Shot.Name, Step, *What, Box.Max.Y - PageAt.Y, LinePx));
			};
			auto HeadLook = [&](const FIntRect& Head)
			{
				// The head row's one look (2026-11-28): the 1 css px thin-line over the table's full width, no 2 px rule, the table's
				// ground behind it (the table has rows here).
				const PersonalUIPageRuleCheck::FHeadLook Look = PersonalUIPageRuleCheck::Measure(Client, Head, PersonalUISizes::Px(PersonalUISizes::ESize::Outline, Step));
				TestEqual(At + TEXT(": ") + Shot.Name + TEXT(": the head's line is thin-line over the table's full width"), Look.LineMisses, 0);
				TestTrue(At + TEXT(": ") + Shot.Name + TEXT(": the head's line is 1 css px (no 2 px rule)"), Look.bOneLine);
				TestTrue(At + TEXT(": ") + Shot.Name + FString::Printf(TEXT(": the head on the table's ground (%02x%02x%02x)"), Look.Ground.R, Look.Ground.G, Look.Ground.B),
					PersonalUIPageRuleCheck::Near(Look.Ground, PersonalUIPageRuleCheck::TableGround(), 3));
				Heads.Add(FString::Printf(TEXT("%s | %d | line %d of %d thin-line | one line %s | ground %02x%02x%02x"), Shot.Name, Step, Look.LineSamples - Look.LineMisses,
					Look.LineSamples, Look.bOneLine ? TEXT("yes") : TEXT("no"), Look.Ground.R, Look.Ground.G, Look.Ground.B));
			};
			if (Shot.Page == EPersonalUIQuestsPage::Contracts)
			{
				// Status 175 css px wide (191 with its padding) at the list's right edge; the box down to the bottom line.
				const FIntRect Box = Of(P->GetScrollBox()), Head = Of(P->GetTableHead()), Status = Of(P->GetHeadBoxes()[1]);
				Rule(TEXT("Contracts: Status's text 175 css px from the list's right edge less its padding"), Head.Max.X - Status.Min.X, Css(183.f, Step));
				Rule(TEXT("Contracts: the table to 24 left of the 320 css px column"), Box.Width(), Css(PageArea.Right() - 344.f, Step) - Css(16.f, Step));
				OnLine(TEXT("the table"), Box);
				HeadLook(Head);
			}
			else if (Shot.Page == EPersonalUIQuestsPage::Journal)
			{
				// The bottom row (New, Delete, Location's field and Record) ends on the line; the table and the notes end together.
				OnLine(TEXT("New"), Of(P->GetNewButton()));
				OnLine(TEXT("Location's field"), Of(P->GetLocationField()));
				OnLine(TEXT("Record"), Of(P->GetRecordButton()));
				Rule(TEXT("Journal: the table and the notes end together"), Of(P->GetScrollBox()).Max.Y, Of(P->GetNotesField()).Max.Y);
				Rule(TEXT("Journal: Record at the content area's right"), Of(P->GetRecordButton()).Max.X - PageAt.X, Css(PageArea.Right(), Step));
				HeadLook(Of(P->GetTableHead()));
			}
			else if (P->GetReadBox())
			{
				OnLine(TEXT("the page's box"), Of(P->GetReadBox()));
			}
			const TArray<FRefRect> Boxes = RefRects(Ref, TEXT("scroll_boxes")), Bars = RefRects(Ref, TEXT("scrollbars"));
			if (Boxes.Num() && TestTrue(At + TEXT(": the scroll box"), P->GetScrollBox().IsValid()))
			{
				Check(TEXT("scroll box"), Of(P->GetScrollBox()), Boxes[0]);
				if (Bars.Num() && P->GetScrollBox()->IsNeeded())
				{
					Check(TEXT("scrollbar"), Of(P->GetScrollBox()->GetBar()), Bars[0]);
				}
				else if (Bars.Num())
				{
					Reported.Add(FString::Printf(TEXT("%s: %s: the list fits, no bar (the reference's bar left out)"), *At, Shot.Name));
				}
				BarShown.Add(FString::Printf(TEXT("%s %d: %s"), Shot.Name, Step, P->GetScrollBox()->IsNeeded() ? TEXT("bar") : TEXT("no bar")));
			}
			// 2026-11-27: with no bar the table runs the box's whole inside (the card draws a bar to show its place): a piece that
			// ends at the reference's bar ends at the box's edge, and a column in the right half moves with it.
			const bool bNoBar = Bars.Num() && Boxes.Num() && P->GetScrollBox() && !P->GetScrollBox()->IsNeeded();
			auto ToBar = [&](FRefRect R)
			{
				if (bNoBar)
				{
					const FRefRect& Bar = Bars[0];
					const FRefRect& Box = Boxes[0];
					// As the client's list canvas: a piece wholly in the right half of the content (up to the bar) moves, one that
					// reaches into it ends that much further.
					const double Half = Box.X + (Bar.X - Box.X) / 2.0;
					if (R.X >= Half && R.X < Bar.X)
					{
						R.X += Bar.W;
					}
					else if (R.X < Half && R.X + R.W > Half && R.X + R.W <= Bar.X + 1.0)
					{
						R.W += Bar.W;
					}
				}
				return R;
			};
			for (const FRefText& H : RefTexts(Ref, TEXT("headings"), TEXT("text")))
			{
				// Package check (gvbz, 2026-12-12): the name is the first value row, not the palette's heading; its place is checked in ContractName.
				TestTrue(At + TEXT(": the name ") + H.Text, P->GetContractNameBox().IsValid() && FString::Join(P->GetContractNameLines(), TEXT(" ")) == H.Text);
			}
			const TArray<TSharedPtr<FJsonObject>> StatRows = Objects(Ref, TEXT("stat_rows"));
			for (int32 I = 0; I < StatRows.Num(); ++I)
			{
				const FString Label = StatRows[I]->GetStringField(TEXT("label"));
				const FRefRect V = RectField(StatRows[I]->GetArrayField(TEXT("values"))[0]->AsObject(), TEXT("rect"));
				TSharedPtr<SWidget> Row, Value;
				if (Shot.Page == EPersonalUIQuestsPage::Contracts && P->GetStatRows().IsValidIndex(I))
				{
					Row = P->GetStatRows()[I];
					Value = P->GetStatRows()[I]->GetValueBox();
				}
				else if (Shot.Page == EPersonalUIQuestsPage::Books)
				{
					Row = P->GetAuthorRow();
					Value = P->GetAuthorValue();
				}
				if (TestTrue(At + TEXT(": the row ") + Label, Row.IsValid()))
				{
					Check(TEXT("row ") + Label, Of(Row), RectField(StatRows[I], TEXT("rect")));
					CheckAt(TEXT("value ") + Label + TEXT("'s right end"), FVector2D(Of(Value).Max.X, 0.0), FVector2D(V.X + V.W, 0.0));
				}
			}
			// The buttons, the fields, the dropdowns, the gems, the labels, the icon slot.
			TMap<FString, TSharedPtr<SWidget>> Named;
			Named.Add(TEXT("Abandon"), P->GetAbandon());
			Named.Add(TEXT("Reset"), P->GetResetButton());
			Named.Add(TEXT("New"), P->GetNewButton());
			Named.Add(TEXT("Delete"), P->GetDeleteButton());
			Named.Add(TEXT("Record"), P->GetRecordButton());
			Named.Add(TEXT("New Page"), P->GetNewPageButton());
			Named.Add(TEXT("Delete Page"), P->GetDeletePageButton());
			Named.Add(TEXT("Search"), P->GetSearchField());
			Named.Add(TEXT("Title"), P->GetTitleField());
			Named.Add(TEXT("Label"), P->GetLabelField());
			Named.Add(TEXT("Location"), P->GetLocationField());
			Named.Add(TEXT("Notes"), P->GetNotesField());
			Named.Add(TEXT("Page Text"), P->GetBookArea());
			Named.Add(TEXT("Book"), P->GetBookSelect());
			Named.Add(TEXT("Page"), P->GetPageSelect());
			Named.Add(TEXT("Move Page Up"), P->GetUpGem());
			Named.Add(TEXT("Move Page Down"), P->GetDownGem());
			auto CheckNamed = [&](const TCHAR* Key, const TCHAR* TextKey)
			{
				for (const FRefText& T : RefTexts(Ref, Key, TextKey))
				{
					const TSharedPtr<SWidget> W = Named.FindRef(T.Text);
					if (TestTrue(FString::Printf(TEXT("%s: %s %s"), *At, Key, *T.Text), W.IsValid()))
					{
						Check(FString(Key) + TEXT(" ") + T.Text, Of(W), T.Rect);
					}
				}
			};
			CheckNamed(TEXT("buttons"), TEXT("text"));
			CheckNamed(TEXT("inputs"), TEXT("label"));
			CheckNamed(TEXT("text_areas"), TEXT("label"));
			CheckNamed(TEXT("dropdowns"), TEXT("label"));
			CheckNamed(TEXT("gems"), TEXT("label"));
			for (const FRefText& T : RefTexts(Ref, TEXT("labels"), TEXT("text")))
			{
				const int32 I = P->GetLabelTexts().IndexOfByKey(T.Text);
				if (TestTrue(At + TEXT(": the label ") + T.Text, P->GetLabels().IsValidIndex(I)))
				{
					Check(TEXT("label ") + T.Text, Of(P->GetLabels()[I]), T.Rect);
				}
			}
			const TArray<FRefRect> IconSlots = RefRects(Ref, TEXT("icon_slots"));
			if (IconSlots.Num())
			{
				Check(TEXT("icon slot"), Of(P->GetBookSlot()), IconSlots[0]);
			}
			// The tables: the head and its texts, the rows.
			const TArray<FRefText> Head = RefTexts(Ref, TEXT("table_head"), TEXT("text"));
			if (Head.Num())
			{
				const FRefText& Last = Head.Last();
				Check(TEXT("the table's head"), Of(P->GetTableHead()), ToBar(FRefRect{Head[0].Rect.X, Head[0].Rect.Y, Last.Rect.X + Last.Rect.W - Head[0].Rect.X, Head[0].Rect.H}));
				for (int32 I = 0; I < Head.Num() && I < P->GetHeadBoxes().Num(); ++I)
				{
					CheckAt(TEXT("head ") + Head[I].Text + TEXT("'s left"), FVector2D(Of(P->GetHeadBoxes()[I]).Min.X, 0.0), FVector2D(ToBar(Head[I].Rect).X + Css(8.f, Step), 0.0));
				}
			}
			const TArray<TSharedPtr<FJsonObject>> TableRows = Objects(Ref, TEXT("table_rows"));
			for (int32 I = 0; I < TableRows.Num(); ++I)
			{
				const TSharedPtr<SWidget> Row = Shot.Page == EPersonalUIQuestsPage::Contracts
					? TSharedPtr<SWidget>(P->GetContractIds().IsValidIndex(I) ? P->GetContractRow(P->GetContractIds()[I]) : nullptr)
					: TSharedPtr<SWidget>(P->GetJournalRow(I));
				if (TestTrue(FString::Printf(TEXT("%s: table row %d"), *At, I + 1), Row.IsValid()))
				{
					Check(FString::Printf(TEXT("table row %d"), I + 1), Of(Row), ToBar(RectField(TableRows[I], TEXT("rect"))));
				}
			}
			const TArray<FRefText> OtherText = RefTexts(Ref, TEXT("other_text"), TEXT("text"));
			if (OtherText.Num())
			{
				// The text's left and its first glyph line's top (the line box less its half-leading: 16/21 has 1.5 css px, 16/26 has 4).
				const TSharedPtr<SWidget> Text = Shot.Page == EPersonalUIQuestsPage::Contracts ? P->GetContractText() : P->GetReadText();
				const double Lead = Shot.Page == EPersonalUIQuestsPage::Contracts ? 1.5 : 4.0;
				if (TestTrue(At + TEXT(": the text"), Text.IsValid()))
				{
					CheckAt(TEXT("the text's place"), FVector2D(Of(Text).Min.X, Of(Text).Min.Y + Lead * Step / 100.0), FVector2D(OtherText[0].Rect.X, OtherText[0].Rect.Y));
				}
			}

			// The text areas' first line (their text is left out of the pixels below): where the card puts it.
			for (const FRefText& T : RefTexts(Ref, TEXT("text_areas"), TEXT("label")))
			{
				const FIntRect Inside(FMath::RoundToInt(T.Rect.X) + Css(4.f, Step), FMath::RoundToInt(T.Rect.Y) + Css(4.f, Step), FMath::RoundToInt(T.Rect.X + T.Rect.W) - Css(20.f, Step),
					FMath::RoundToInt(T.Rect.Y) + Css(60.f, Step));
				CheckAt(TEXT("the first line in ") + T.Text, FVector2D(0.0, FirstInkRow(Client, Inside)), FVector2D(0.0, FirstInkRow(Reference, Inside)));
			}

			// Pixels: text, the fields' insides, icons and the scrollbar left out (examples, or drawn by another font engine).
			TArray<FIntRect> Skip;
			auto SkipWidget = [&](const TSharedPtr<SWidget>& W, int32 Grow) { if (W) { const FIntRect R = Of(W); Skip.Add(FIntRect(R.Min - FIntPoint(Grow, Grow), R.Max + FIntPoint(Grow, Grow))); } };
			auto SkipInside = [&](const TSharedPtr<SWidget>& W, float InCss) { if (W) { const FIntRect R = Of(W); const int32 In = Css(InCss, Step); Skip.Add(FIntRect(R.Min + FIntPoint(In, In), R.Max - FIntPoint(In, In))); } };
			auto SkipRef = [&](const FRefRect& R, int32 Grow) { Skip.Add(FIntRect(FMath::FloorToInt(R.X) - Grow, FMath::FloorToInt(R.Y) - Grow, FMath::CeilToInt(R.X + R.W) + Grow, FMath::CeilToInt(R.Y + R.H) + Grow)); };
			auto SkipRefInside = [&](const FRefRect& R, float InCss) { const double In = Css(InCss, Step); SkipRef(FRefRect{R.X + In, R.Y + In, R.W - 2 * In, R.H - 2 * In}, 0); };
			for (const TSharedPtr<SWidget>& W : P->GetLabels())
			{
				SkipWidget(W, 3);
			}
			for (const FRefText& T : RefTexts(Ref, TEXT("labels"), TEXT("text")))
			{
				SkipRef(T.Rect, 3);
			}
			for (const TSharedPtr<SWidget>& W : P->GetHeadBoxes())
			{
				SkipWidget(W, 4);
			}
			for (const FRefText& T : Head)
			{
				SkipRef(FRefRect{T.Rect.X + Css(4.f, Step), T.Rect.Y + Css(2.f, Step), T.Rect.W - Css(8.f, Step), T.Rect.H - Css(6.f, Step)}, 1);
			}
			for (const TSharedPtr<FJsonObject>& Row : TableRows)
			{
				for (const TSharedPtr<FJsonValue>& Cell : Row->GetArrayField(TEXT("cells")))
				{
					const FRefRect R = RectField(Cell->AsObject(), TEXT("rect"));
					SkipRef(FRefRect{R.X + Css(4.f, Step), R.Y + Css(3.f, Step), R.W - Css(8.f, Step), R.H - Css(6.f, Step)}, 1);
				}
			}
			for (const int32 Cid : P->GetContractIds())
			{
				for (const TSharedPtr<SWidget>& W : P->GetContractCells(Cid))
				{
					SkipWidget(W, 3);
				}
			}
			for (const int32 Index : P->GetJournalRowIndexes())
			{
				for (const TSharedPtr<SWidget>& W : P->GetJournalCells(Index))
				{
					SkipWidget(W, 3);
				}
			}
			if (P->GetContractNameRow())
			{
				SkipWidget(P->GetContractNameRow()->GetLabelBox(), 3);
				SkipWidget(P->GetContractNameBox(), 3);
			}
			for (const TSharedPtr<SPersonalUICharacterRow>& Row : P->GetStatRows())
			{
				SkipWidget(Row->GetLabelBox(), 3);
				SkipWidget(Row->GetValueBox(), 3);
			}
			SkipWidget(P->GetAuthorLabel(), 3);
			SkipWidget(P->GetAuthorValue(), 3);
			for (const TSharedPtr<FJsonObject>& Row : StatRows)
			{
				const FRefRect R = RectField(Row, TEXT("rect"));
				SkipRef(FRefRect{R.X, R.Y + 1, double(Css(140.f, Step)), R.H - 2}, 1);
				SkipRef(RectField(Row->GetArrayField(TEXT("values"))[0]->AsObject(), TEXT("rect")), 3);
			}
			for (const FRefText& T : OtherText)
			{
				SkipRef(T.Rect, 4);
			}
			SkipWidget(P->GetContractText(), 4);
			SkipWidget(P->GetReadText(), 4);
			SkipWidget(P->GetEmptyLine(), 4);
			// The buttons' labels, the fields' and the dropdowns' insides, the icon slot's inside.
			for (const TSharedPtr<SWidget>& W : {P->GetAbandon(), P->GetResetButton(), P->GetNewButton(), P->GetDeleteButton(), P->GetRecordButton(), P->GetNewPageButton(),
				P->GetDeletePageButton()})
			{
				SkipInside(W, 4.f);
			}
			for (const FRefText& T : RefTexts(Ref, TEXT("buttons"), TEXT("text")))
			{
				SkipRefInside(T.Rect, 4.f);
			}
			for (const TSharedPtr<SWidget>& W : {StaticCastSharedPtr<SWidget>(P->GetSearchField()), StaticCastSharedPtr<SWidget>(P->GetTitleField()),
				StaticCastSharedPtr<SWidget>(P->GetLabelField()), StaticCastSharedPtr<SWidget>(P->GetLocationField()), StaticCastSharedPtr<SWidget>(P->GetNotesField()),
				StaticCastSharedPtr<SWidget>(P->GetBookArea())})
			{
				SkipInside(W, 4.f);
			}
			for (const TCHAR* Key : {TEXT("inputs"), TEXT("text_areas")})
			{
				for (const FRefText& T : RefTexts(Ref, Key, TEXT("label")))
				{
					SkipRefInside(T.Rect, 4.f);
				}
			}
			for (const TSharedPtr<SWidget>& W : {StaticCastSharedPtr<SWidget>(P->GetBookSelect()), StaticCastSharedPtr<SWidget>(P->GetPageSelect())})
			{
				if (W)
				{
					// The face's text (centered on green): the middle of the face, its arrow kept.
					const FIntRect R = Of(W);
					Skip.Add(FIntRect(R.Min.X + Css(4.f, Step), R.Min.Y + Css(4.f, Step), R.Max.X - Css(30.f, Step), R.Max.Y - Css(4.f, Step)));
				}
			}
			for (const FRefText& T : RefTexts(Ref, TEXT("dropdowns"), TEXT("label")))
			{
				SkipRef(FRefRect{T.Rect.X + Css(4.f, Step), T.Rect.Y + Css(4.f, Step), T.Rect.W - Css(34.f, Step), T.Rect.H - Css(8.f, Step)}, 0);
			}
			for (const FRefRect& R : IconSlots)
			{
				SkipRefInside(R, 2.f);
			}
			if (P->GetScrollBox() && P->GetScrollBox()->IsNeeded())
			{
				const FIntRect Bar = Of(P->GetScrollBox()->GetBar());
				const int32 Cap = PersonalUISizes::Px(PersonalUISizes::ESize::ScrollArrow, Step);
				Skip.Add(FIntRect(Bar.Min.X, Bar.Min.Y + Cap, Bar.Max.X, Bar.Max.Y - Cap));
			}
			else if (Bars.Num())
			{
				SkipRef(FRefRect{Bars[0].X - Css(2.f, Step), Bars[0].Y, Bars[0].W + Css(2.f, Step), Bars[0].H}, 1);
			}
			for (const TSharedPtr<SPersonalUITabs>& Tabs : {PersonalUIMenu::FindWidget(Id)->GetSectionTabs(), PersonalUIMenu::FindWidget(Id)->GetPageTabs()})
			{
				if (!Tabs)
				{
					continue;
				}
				const int32 In = Css(4.f, Step);
				for (const TSharedPtr<SPersonalUITab>& Tab : Tabs->GetTabs())
				{
					const FIntRect T = Of(Tab);
					Skip.Add(FIntRect(T.Min.X + In - 2, T.Min.Y + In - 2, T.Max.X - In + 2, T.Max.Y + 2));
				}
			}
			double Sum = 0;
			int64 Count = 0, Over = 0;
			FPicture Diff = Client;
			for (int32 Y = 0; Y < FMath::Min(Client.H, Reference.H); ++Y)
			{
				for (int32 X = 0; X < FMath::Min(Client.W, Reference.W); ++X)
				{
					const FIntPoint Pt(X, Y);
					const bool bSkip = Skip.ContainsByPredicate([&Pt](const FIntRect& R) { return R.Contains(Pt); });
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

		// Text centering (the theme's rule: single-line text on its capitals, within 0.6 px): the table heads and rows, the labels over
		// their fields, the dropdowns' text, the buttons, Author.
		{
			SPersonalUIQuestsPage::SetLabelsForTests(TEXT("HHHH"));
			ON_SCOPE_EXIT { SPersonalUIQuestsPage::SetLabelsForTests(FString()); };
			FPersonalUIQuestsSnapshot Caps;
			Caps.bValid = true;
			for (int32 I = 0; I < 2; ++I)
			{
				FPersonalUIContract C;
				C.Id = 500 + I;
				C.Name = TEXT("HHHH");
				C.Status = TEXT("HHHH");
				C.SortStatus = C.Status;
				Caps.Contracts.Add(C);
			}
			Caps.Books = {BookItem(1002, TEXT("HHHH"))};
			TArray<FPersonalUIJournalPage> Pages;
			Pages.AddDefaulted(2);
			Pages[0].Title = Pages[1].Title = TEXT("HHHH");
			WriteFile(F.JournalFile, Pages);
			IFileManager::Get().SetTimeStamp(*F.JournalFile, FDateTime::UtcNow() + FTimespan::FromSeconds(120.0));
			for (const EPersonalUIQuestsPage Which : {EPersonalUIQuestsPage::Contracts, EPersonalUIQuestsPage::Journal, EPersonalUIQuestsPage::Books})
			{
				PersonalUIMenu::CloseAll(TEXT("test"));
				PersonalUIQuests::Tick(0.f);
				FACEBookInfo Book = MakeBook(1002, 3, 1000, {{TEXT("Text"), PlayerGuid}});
				Book.PageAuthors[0].Name = TEXT("HHHH");
				FPersonalNewInterface::SetBookForTests(*F.Session, PlayerGuid, Book);
				PersonalUIQuests::SetSnapshotForTests(&Caps);
				const FString Id = PersonalUIMenu::OpenNew(Section(), int32(Which), FString(), TEXT("test"));
				D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
				PersonalUIQuests::Tick(0.f);
				Render(Root, Screen);
				const TSharedPtr<SPersonalUIQuestsPage> P = PageOf(Id);
				if (!P)
				{
					continue;
				}
				Render(Root, Screen);
				const FPicture Pic = Render(Root, Screen);
				auto Measure = [&](const FString& Name, const FIntRect& Area, double Middle)
				{
					const FCaps C = MeasureCaps(Pic, Area);
					const double Off = C.Middle() - Middle;
					TestTrue(FString::Printf(TEXT("%s: %s on its capitals (off %+.2f px)"), *At, *Name, Off), C.bFound && FMath::Abs(Off) <= 0.6);
					Centering.Add(FString::Printf(TEXT("%s | %d | capitals off %+.2f px"), *Name, Step, Off));
				};
				auto Head = [&](const TCHAR* Name)
				{
					const FIntRect H = RectOf(P->GetTableHead());
					const double Middle = H.Min.Y + Css(4.f, Step) + (Css(4.f + float(PersonalUISizes::TextLineCss), Step) - Css(4.f, Step)) / 2.0;
					const FIntRect B = RectOf(P->GetHeadBoxes()[0]);
					Measure(Name, FIntRect(B.Min.X - 2, H.Min.Y + 1, B.Max.X + 2, H.Max.Y - Css(2.f, Step)), Middle);
				};
				auto Row = [&](const TCHAR* Name, const TSharedPtr<SWidget>& RowWidget, const TSharedPtr<SWidget>& Cell)
				{
					const FIntRect R = RectOf(RowWidget), T = RectOf(Cell);
					Measure(Name, FIntRect(T.Min.X - 2, R.Min.Y + 1, T.Min.X + Css(80.f, Step), R.Max.Y - 1), R.Min.Y + R.Height() / 2.0);
				};
				auto Button = [&](const TCHAR* Name, const TSharedPtr<SPersonalUIButton>& B, bool bLow)
				{
					const FIntRect R = RectOf(B);
					const PersonalUIFrame::FSpan Inside = SPersonalUIButton::InsidePx(EPersonalUIButtonColor::Red, bLow, Step);
					Measure(Name, FIntRect(R.Min.X + Css(4.f, Step), R.Min.Y + 1, R.Max.X - Css(4.f, Step), R.Max.Y - 1), R.Min.Y + (Inside.Top + Inside.Bottom) / 2.0);
				};
				auto LabelAt = [&](int32 I)
				{
					const FIntRect L = RectOf(P->GetLabels()[I]);
					const FIntRect Box(L.Min, L.Min + FIntPoint(Css(100.f, Step), Css(float(PersonalUISizes::TextLineCss), Step)));
					Measure(TEXT("Label over a field (") + P->GetLabelTexts()[I] + TEXT(")"), FIntRect(Box.Min.X - 2, Box.Min.Y - 1, Box.Max.X, Box.Max.Y + 1),
						Box.Min.Y + Box.Height() / 2.0);
				};
				if (Which == EPersonalUIQuestsPage::Contracts)
				{
					Head(TEXT("Table head (Contract)"));
					Row(TEXT("Table row (a contract)"), P->GetContractRow(P->GetContractIds()[1]), P->GetContractCells(P->GetContractIds()[1])[0]);
					Button(TEXT("Button (Abandon)"), P->GetAbandon(), false);
				}
				else if (Which == EPersonalUIQuestsPage::Journal)
				{
					Head(TEXT("Table head (#)"));
					Row(TEXT("Table row (a page)"), P->GetJournalRow(1), P->GetJournalCells(1)[1]);
					LabelAt(0);
					Button(TEXT("Button, low (Reset)"), P->GetResetButton(), true);
					Button(TEXT("Button (New)"), P->GetNewButton(), false);
				}
				else
				{
					LabelAt(0);
					// The Book dropdown's face: its text centered inside the frame as drawn.
					const TSharedPtr<SPersonalUISelectFace> Face = P->GetBookSelect()->GetFace();
					const FIntRect R = RectOf(Face);
					const PersonalUIFrame::FSpan Inside = SPersonalUISelectFace::InsidePx(true, Step);
					Measure(TEXT("Dropdown (Book)"), FIntRect(R.Min.X + Css(40.f, Step), R.Min.Y + 1, R.Max.X - Css(40.f, Step), R.Max.Y - 1), R.Min.Y + (Inside.Top + Inside.Bottom) / 2.0);
					const FIntRect A = RectOf(P->GetAuthorRow());
					const FIntRect AL = RectOf(P->GetAuthorLabel()), AV = RectOf(P->GetAuthorValue());
					Measure(TEXT("Author (label)"), FIntRect(AL.Min.X - 2, A.Min.Y, AL.Max.X + 2, A.Max.Y), A.Min.Y + A.Height() / 2.0);
					Measure(TEXT("Author (name)"), FIntRect(AV.Min.X - 2, A.Min.Y, AV.Max.X + 2, A.Max.Y), A.Min.Y + A.Height() / 2.0);
					Button(TEXT("Button (New Page)"), P->GetNewPageButton(), false);
				}
			}
		}
	}
	TArray<FString> All = Summary;
	All.Add(TEXT(""));
	All.Append(Centering);
	All.Add(TEXT(""));
	All.Add(TEXT("Bars (only while there is something to scroll):"));
	All.Append(BarShown);
	All.Add(TEXT(""));
	All.Add(TEXT("Places more than 2 px off at the other steps, and bars left out (reported):"));
	All.Append(Reported);
	All.Add(TEXT(""));
	All.Add(TEXT("The spacing rule (2026-11-28): filling boxes on the bottom line"));
	All.Append(SpacingLines);
	All.Add(TEXT(""));
	All.Add(TEXT("Table heads (2026-11-28)"));
	All.Append(Heads);
	FFileHelper::SaveStringArrayToFile(All, *(Out / TEXT("Summary.txt")));
	return true;
}
// 2026-11-28, fixes from the in-game checks (1): New Page right after typing on the page. The press takes the keyboard from the text
// area first (the page is sent), then the release must still click New Page: two pages made with one click each, in a row; and a
// click while the book is read again after a new page waits too.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIQuestsNewPageClicksTest, "ACE.Personal.UI.Quests.NewPageClicks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIQuestsNewPageClicksTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIQuestsTests;
	FQuestsFixture F(TEXT("NewPageClicks"));
	FPersonalUIQuestsSnapshot S;
	S.bValid = true;
	S.Books = {BookItem(1002, TEXT("Blank Book"))};
	PersonalUIQuests::SetSnapshotForTests(&S);
	const FString Id = Open(EPersonalUIQuestsPage::Books);
	TSharedPtr<SPersonalUIQuestsPage> P = PageOf(Id);
	if (!TestTrue(TEXT("The Books page"), P.IsValid()))
	{
		return false;
	}
	PersonalUIQuests::SelectBook(1002, TEXT("test"));
	F.OpenBook(MakeBook(1002, 5, 200, {{TEXT(""), PlayerGuid}}));
	P->Tick(FGeometry(), 0.0, 0.f);
	if (!TestTrue(TEXT("The writing form with New Page"), P->GetNewPageButton().IsValid() && P->GetBookArea().IsValid()))
	{
		return false;
	}
	// One New Page as the mouse does it: typed on the page; the press: the text area loses the keyboard (the page is sent); the release: the click.
	auto ClickNewPageAfterTyping = [&](const TCHAR* Typed)
	{
		PersonalUIQuests::TypeBookText(Typed, TEXT("typed"));
		PersonalUIQuests::SaveBookText(TEXT("the text area lost the keyboard"));
		PersonalUIQuests::ReadNow();
		P->Tick(FGeometry(), 0.0, 0.f);
		const bool bAvailable = P->GetNewPageButton()->CanAct();
		P->GetNewPageButton()->Click();
		return bAvailable;
	};
	auto ServerAnswers = [&](bool bRefreshComes)
	{
		FPersonalNewInterface::AnswerBookWriteForTests(*F.Session, true);
		if (!bRefreshComes)
		{
			FPersonalNewInterface::SetBookRefreshForTests(*F.Session, true);
		}
		PersonalUIQuests::Tick(0.f);
		PersonalUIQuests::ReadNow();
		P->Tick(FGeometry(), 0.0, 0.f);
	};
	TestTrue(TEXT("First New Page: still available after the press sent the page"), ClickNewPageAfterTyping(TEXT("Page one")));
	TestEqual(TEXT("First: the page being sent"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session), FString(TEXT("modify 0 'Page one' then 0")));
	ServerAnswers(true);
	TestEqual(TEXT("First: then the add, from the one click"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session), FString(TEXT("add 1")));
	ServerAnswers(true);
	TestEqual(TEXT("First: two pages, the new one shown"), FString::Printf(TEXT("%d %d"), F.Session->GetBookInfo().NumPages, F.Session->GetBookInfo().CurrentPage), FString(TEXT("2 1")));
	TestTrue(TEXT("Second New Page right after: still available after the press sent the page"), ClickNewPageAfterTyping(TEXT("Page two")));
	ServerAnswers(true);
	TestEqual(TEXT("Second: then the add, from the one click"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session), FString(TEXT("add 2")));
	// The add answered, the book's data not yet back (the session reads the book again after every add): a click waits for it.
	ServerAnswers(false);
	TestEqual(TEXT("Second: three pages"), F.Session->GetBookInfo().NumPages, 3);
	TestTrue(TEXT("While the book is read again: New Page available"), P->GetNewPageButton()->CanAct());
	const int32 Before = FPersonalNewInterface::BookWritesSentForTests();
	P->GetNewPageButton()->Click();
	TestEqual(TEXT("While the book is read again: the click waits"), FPersonalNewInterface::BookWritesSentForTests(), Before);
	FPersonalNewInterface::SetBookRefreshForTests(*F.Session, false);
	PersonalUIQuests::Tick(0.f);
	TestEqual(TEXT("The book's data back: then the add"), FPersonalNewInterface::PendingBookWriteForTests(*F.Session), FString(TEXT("add 3")));
	ServerAnswers(true);
	TestEqual(TEXT("Four pages from three clicks"), F.Session->GetBookInfo().NumPages, 4);
	PersonalUIQuests::SetSnapshotForTests(nullptr);
	return true;
}

// 2026-11-28, fixes 2 (1): Delete Page right after typing on the page, as New Page: the press takes the keyboard from the text area (the
// page is sent), the release must still click Delete Page (its question), and Delete deletes the page after the page's answer. Two in a
// row with one click each, one without typing, and New Page still one click.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIQuestsDeletePageClicksTest, "ACE.Personal.UI.Quests.DeletePageClicks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIQuestsDeletePageClicksTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIQuestsTests;
	FQuestsFixture F(TEXT("DeletePageClicks"));
	FPersonalUIQuestsSnapshot S;
	S.bValid = true;
	S.Books = {BookItem(1002, TEXT("Blank Book"))};
	PersonalUIQuests::SetSnapshotForTests(&S);
	const FString Id = Open(EPersonalUIQuestsPage::Books);
	TSharedPtr<SPersonalUIQuestsPage> P = PageOf(Id);
	if (!TestTrue(TEXT("The Books page"), P.IsValid()))
	{
		return false;
	}
	PersonalUIQuests::SelectBook(1002, TEXT("test"));
	F.OpenBook(MakeBook(1002, 10, 200, {{TEXT("One"), PlayerGuid}, {TEXT("Two"), PlayerGuid}, {TEXT("Three"), PlayerGuid},
		{TEXT("Four"), PlayerGuid}, {TEXT("Five"), PlayerGuid}}));
	P->Tick(FGeometry(), 0.0, 0.f);
	if (!TestTrue(TEXT("The writing form with Delete Page"), P->GetDeletePageButton().IsValid() && P->GetBookArea().IsValid()))
	{
		return false;
	}
	auto Pages = [&] { return FString::Printf(TEXT("%d %d"), F.Session->GetBookInfo().NumPages, F.Session->GetBookInfo().CurrentPage); };
	auto Pending = [&] { return FPersonalNewInterface::PendingBookWriteForTests(*F.Session); };
	auto ServerAnswers = [&]
	{
		FPersonalNewInterface::AnswerBookWriteForTests(*F.Session, true);
		PersonalUIQuests::Tick(0.f);
		PersonalUIQuests::ReadNow();
		P->Tick(FGeometry(), 0.0, 0.f);
	};
	// One Delete Page as the mouse does it: typed on the page; the press: the text area loses the keyboard (the page is sent); the
	// release: the click, which asks. True when the button was still available and the question came.
	auto ClickDeleteAfterTyping = [&](const TCHAR* Typed)
	{
		if (Typed)
		{
			PersonalUIQuests::TypeBookText(Typed, TEXT("typed"));
			PersonalUIQuests::SaveBookText(TEXT("the text area lost the keyboard"));
			PersonalUIQuests::ReadNow();
			P->Tick(FGeometry(), 0.0, 0.f);
		}
		const bool bAvailable = P->GetDeletePageButton()->CanAct();
		F.Asked.Reset();
		P->GetDeletePageButton()->Click();
		return bAvailable && F.Asked.Num() == 1 && F.Asked[0].Title == TEXT("Delete Page");
	};
	TestTrue(TEXT("First Delete Page: still available after the press sent the page, and it asks"), ClickDeleteAfterTyping(TEXT("Typed on one")));
	TestEqual(TEXT("First: the page being sent"), Pending(), FString(TEXT("modify 0 'Typed on one' then 0")));
	const int32 BeforeReply = FPersonalNewInterface::BookWritesSentForTests();
	F.Reply(TEXT("Delete"));
	TestEqual(TEXT("First: Delete waits for the page's answer (nothing more sent)"), FPersonalNewInterface::BookWritesSentForTests(), BeforeReply);
	ServerAnswers();
	TestEqual(TEXT("First: then the delete, from the one click"), Pending(), FString(TEXT("delete 0 then 1")));
	TestFalse(TEXT("While the delete waits: Delete Page not available (the shown page is going away)"), P->GetDeletePageButton()->CanAct());
	ServerAnswers();
	TestEqual(TEXT("First: four pages, the first shown"), Pages(), FString(TEXT("4 0")));
	TestEqual(TEXT("First: the page that was second shows"), F.Session->GetBookInfo().Pages[0], FString(TEXT("Two")));
	TestTrue(TEXT("Second Delete Page right after: still available after the press sent the page, and it asks"), ClickDeleteAfterTyping(TEXT("Typed on two")));
	F.Reply(TEXT("Delete"));
	ServerAnswers();
	TestEqual(TEXT("Second: then the delete, from the one click"), Pending(), FString(TEXT("delete 0 then 1")));
	ServerAnswers();
	TestEqual(TEXT("Second: three pages"), Pages(), FString(TEXT("3 0")));
	TestTrue(TEXT("Third, not typed: one click asks"), ClickDeleteAfterTyping(nullptr));
	F.Reply(TEXT("Delete"));
	TestEqual(TEXT("Third: the delete at once"), Pending(), FString(TEXT("delete 0 then 1")));
	ServerAnswers();
	TestEqual(TEXT("Third: two pages"), Pages(), FString(TEXT("2 0")));
	// New Page still one click after typing.
	PersonalUIQuests::TypeBookText(TEXT("Typed on four"), TEXT("typed"));
	PersonalUIQuests::SaveBookText(TEXT("the text area lost the keyboard"));
	PersonalUIQuests::ReadNow();
	P->Tick(FGeometry(), 0.0, 0.f);
	TestTrue(TEXT("New Page: still available after the press sent the page"), P->GetNewPageButton()->CanAct());
	P->GetNewPageButton()->Click();
	ServerAnswers();
	TestEqual(TEXT("New Page: then the add, from the one click"), Pending(), FString(TEXT("add 2")));
	ServerAnswers();
	TestEqual(TEXT("New Page: three pages, the new one shown"), Pages(), FString(TEXT("3 2")));
	PersonalUIQuests::SetSnapshotForTests(nullptr);
	return true;
}

// 2026-11-28 (9): a writable book's New Page and Delete Page end on the content area's bottom line at every step (the text area 463 css px
// at the card's size, from the spacing rule).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIQuestsWritableButtonsTest, "ACE.Personal.UI.Quests.WritableButtons",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIQuestsWritableButtonsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIQuestsTests;
	FQuestsFixture F(TEXT("WritableButtons"));
	FPersonalUIQuestsSnapshot S;
	S.bValid = true;
	S.Books = {BookItem(1002, TEXT("Blank Book"))};
	PersonalUIQuests::SetSnapshotForTests(&S);
	// The five test steps.
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		PersonalUIScale::SetTestStep(Step);
		PersonalUIMenu::CloseAll(TEXT("test"));
		const FString Id = Open(EPersonalUIQuestsPage::Books);
		TSharedPtr<SPersonalUIQuestsPage> P = PageOf(Id);
		if (!TestTrue(TEXT("The Books page"), P.IsValid()))
		{
			return false;
		}
		PersonalUIQuests::SelectBook(1002, TEXT("test"));
		F.OpenBook(MakeBook(1002, 5, 200, {{TEXT("One"), PlayerGuid}}));
		P->Tick(FGeometry(), 0.0, 0.f);
		const TSharedPtr<SPersonalUIPxCanvas> Canvas = P->GetCanvas();
		auto RectOf = [&Canvas](const TSharedPtr<SWidget>& W)
		{
			FChildren* Children = Canvas ? Canvas->GetChildren() : nullptr;
			for (int32 I = 0; W && Children && I < Children->Num(); ++I)
			{
				if (Children->GetChildAt(I) == W.ToSharedRef())
				{
					return Canvas->RectAtWidth(I, Canvas->GetSizePx().X);
				}
			}
			return FIntRect();
		};
		if (!TestTrue(TEXT("The writing form"), P->GetNewPageButton().IsValid() && P->GetDeletePageButton().IsValid() && P->GetBookArea().IsValid()))
		{
			return false;
		}
		const FPersonalUIPageArea Area = FPersonalUIPageArea::ForSection(Section(), Step);
		const int32 Line = PersonalUISizes::CssPx(Area.Bottom(), Step);
		const FIntRect NewRect = RectOf(P->GetNewPageButton()), DeleteRect = RectOf(P->GetDeletePageButton()), AreaRect = RectOf(P->GetBookArea());
		TestEqual(FString::Printf(TEXT("%d%%: New Page ends on the bottom line"), Step), NewRect.Max.Y, Line);
		TestEqual(FString::Printf(TEXT("%d%%: Delete Page ends on the bottom line"), Step), DeleteRect.Max.Y, Line);
		TestTrue(FString::Printf(TEXT("%d%%: the text area ends 14 css px above them (within a pixel)"), Step), FMath::Abs(NewRect.Min.Y - AreaRect.Max.Y - PersonalUISizes::CssPx(14.f, Step)) <= 1);
		if (Step == 100)
		{
			TestEqual(TEXT("100%: the text area 463 css px high"), AreaRect.Height(), 463);
		}
	}
	PersonalUIQuests::SetSnapshotForTests(nullptr);
	return true;
}

// Long check fixes (2026-12-10): a choice in the book list always changes the page. Right after a choice the old book was
// asked for again (the snapshot still had it open) and its reply put it back; now nothing but the chosen book is asked for, also
// with many quick choices and replies coming late.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIQuestsBookChoicesTest, "ACE.Personal.UI.Quests.BookChoices",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIQuestsBookChoicesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIQuestsTests;
	FQuestsFixture F(TEXT("BookChoices"));
	FPersonalUIQuestsSnapshot S;
	S.bValid = true;
	S.Books = {BookItem(1001, TEXT("Red Book")), BookItem(1002, TEXT("Blue Book")), BookItem(1003, TEXT("Green Book"))};
	PersonalUIQuests::SetSnapshotForTests(&S);
	const FString Id = Open(EPersonalUIQuestsPage::Books);
	if (!TestTrue(TEXT("The Books page"), PageOf(Id).IsValid()))
	{
		return false;
	}
	PersonalUIQuests::SelectBook(1001, TEXT("test"));
	F.OpenBook(MakeBook(1001, 3, 200, {{TEXT("Red."), PlayerGuid}}));
	PersonalUIQuests::Tick(0.f);
	TestEqual(TEXT("the first book shows"), PersonalUIQuests::ShownBook(), 1001);
	// Twenty quick choices; each one: chosen, then frames before its reply; only the chosen book is asked for.
	const int32 Order[] = {1002, 1003, 1001, 1003, 1002, 1001, 1002, 1003, 1002, 1001, 1003, 1001, 1002, 1003, 1001, 1002, 1001, 1003, 1003, 1002};
	bool bOnlyChosen = true, bFollows = true;
	int32 Shown = 1001;
	for (const int32 Want : Order)
	{
		F.Opened.Reset();
		PersonalUIQuests::SelectBook(Want, TEXT("test"));
		for (int32 Frame = 0; Frame < 5; ++Frame)
		{
			PersonalUIQuests::Tick(0.f);
		}
		for (const int32 Asked : F.Opened)
		{
			bOnlyChosen &= Asked == Want;
		}
		if (Want != Shown)
		{
			F.OpenBook(MakeBook(Want, 3, 200, {{TEXT("Text."), PlayerGuid}}));
			PersonalUIQuests::Tick(0.f);
		}
		Shown = PersonalUIQuests::ShownBook();
		bFollows &= Shown == Want;
	}
	TestTrue(TEXT("after a choice, only the chosen book is asked for (never the one shown before)"), bOnlyChosen);
	TestTrue(TEXT("the page follows every choice"), bFollows);
	// Two choices before any reply; the first reply comes late: the page ends on the last choice.
	PersonalUIQuests::SelectBook(1002, TEXT("test"));
	PersonalUIQuests::SelectBook(1003, TEXT("test"));
	PersonalUIQuests::Tick(0.f);
	F.OpenBook(MakeBook(1002, 3, 200, {{TEXT("Late."), PlayerGuid}}));
	PersonalUIQuests::Tick(0.f);
	F.OpenBook(MakeBook(1003, 3, 200, {{TEXT("Last."), PlayerGuid}}));
	PersonalUIQuests::Tick(0.f);
	TestEqual(TEXT("a late reply, then the last choice's: the last choice shows"), PersonalUIQuests::ShownBook(), 1003);
	return true;
}

#endif
