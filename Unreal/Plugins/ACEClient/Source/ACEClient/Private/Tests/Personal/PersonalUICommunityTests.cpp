#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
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
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACEChatEntry.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUILayoutResolver.h"
#include "UI/ACEUIResourceResolver.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUICommunity.h"
#include "Personal/UI/PersonalUICommunityModel.h"
#include "Personal/UI/PersonalUICommunityPage.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Tests/Personal/PersonalUIPageRuleCheck.h"
#include "Personal/UI/PersonalUIQuestsPage.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, stage E4: the Community section's tests. The picture helpers are copies of the stage D, E1, E2 and E3 ones
 * (PersonalUIQuestsTests.cpp), in this file's own namespace.
 */
namespace PersonalUICommunityTests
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
}

namespace PersonalUICommunityTests
{
	// --- The Community section's made-up world ------------------------------------------------------------------------------

	constexpr int32 PlayerGuid = 0x50000001;
	constexpr int32 MonarchGuid = 0x50000010;
	constexpr int32 PatronGuid = 0x50000011;
	constexpr int32 VassalOne = 0x50000021;
	constexpr int32 VassalTwo = 0x50000022;
	constexpr int32 FellowTwo = 0x50000031;
	constexpr int32 FellowThree = 0x50000032;
	constexpr int32 OtherPlayer = 0x50000061;
	constexpr int32 Anna = 0x50000041;
	constexpr int32 Zed = 0x50000042;
	constexpr int32 Bob = 0x50000043;
	constexpr int32 CharSquelch = 0x50000051;

	struct FSquelchSent
	{
		bool bAccount = false;
		bool bOn = false;
		int32 Guid = 0;
		FString Name;
	};

	FString Join(const TArray<FString>& Parts)
	{
		return FString::Join(Parts, TEXT(", "));
	}

	FPersonalUICommunitySnapshot Base()
	{
		FPersonalUICommunitySnapshot S;
		S.bValid = true;
		S.PlayerGuid = PlayerGuid;
		for (const int32 O : {PersonalUICommunityOption::IgnoreAllegianceRequests, PersonalUICommunityOption::IgnoreFellowshipRequests, PersonalUICommunityOption::ShareFellowshipXP,
			PersonalUICommunityOption::ShareFellowshipLoot, PersonalUICommunityOption::AutoAcceptFellowshipRequests, PersonalUICommunityOption::AppearOffline})
		{
			S.Options.Add(O, false);
		}
		return S;
	}

	FPersonalUIAllegianceMember Member(int32 Guid, const TCHAR* Name, const TCHAR* Title = TEXT(""), int64 XP = 0)
	{
		FPersonalUIAllegianceMember M;
		M.Guid = Guid;
		M.Name = Name;
		M.Title = Title;
		M.XP = XP;
		return M;
	}

	/** A vassal of a patron who is sworn to a monarch, with two vassals. */
	void AddAllegiance(FPersonalUICommunitySnapshot& S)
	{
		FPersonalUIAllegiance& A = S.Allegiance;
		A.bAny = true;
		A.Name = TEXT("Test Allegiance");
		A.Title = TEXT("Squire");
		A.ShownRank = 3;
		A.Rank = 3;
		A.Followers = 2;
		A.MonarchGuid = MonarchGuid;
		A.PatronGuid = PatronGuid;
		A.bMonarchRow = true;
		A.Monarch = Member(MonarchGuid, TEXT("King Monarch Name"), TEXT("King"));
		A.MonarchFollowers = 1258;
		A.bPatronRow = true;
		A.Patron = Member(PatronGuid, TEXT("Patron Name"), TEXT("Baron"));
		A.Vassals = {Member(VassalOne, TEXT("Yeoman Vassal One"), TEXT("Yeoman"), 1200), Member(VassalTwo, TEXT("Vassal Two"), TEXT(""), 0)};
	}

	FPersonalUIFellow Fellow(int32 Guid, const TCHAR* Name, int32 Level, int32 Share)
	{
		FPersonalUIFellow F;
		F.Guid = Guid;
		F.Name = Name;
		F.Level = Level;
		F.Share = Share;
		F.Health = F.HealthMax = 500;
		F.Stamina = F.StaminaMax = 600;
		F.Mana = F.ManaMax = 400;
		return F;
	}

	/** The player leads a closed fellowship of three. */
	void AddFellowship(FPersonalUICommunitySnapshot& S, bool bLeader = true)
	{
		FPersonalUIFellowship& F = S.Fellowship;
		F.bIn = true;
		F.Name = TEXT("Test Fellows");
		F.LeaderGuid = bLeader ? PlayerGuid : FellowTwo;
		F.bShareXP = true;
		F.Fellows = {Fellow(PlayerGuid, TEXT("Player Name"), 251, 33), Fellow(FellowTwo, TEXT("Fellow Two"), 240, 33), Fellow(FellowThree, TEXT("Fellow Three"), 275, 33)};
	}

	void AddFriends(FPersonalUICommunitySnapshot& S)
	{
		S.Friends = {{Bob, TEXT("Bob"), false}, {Zed, TEXT("Zed"), true}, {Anna, TEXT("Anna"), true}};
		PersonalUICommunityModel::SortFriends(S.Friends);
	}

	void AddSquelches(FPersonalUICommunitySnapshot& S)
	{
		S.Squelches = {{CharSquelch, TEXT("Spammer"), false}, {0, TEXT("Account Name"), true}};
		PersonalUICommunityModel::SortSquelches(S.Squelches);
	}

	struct FCommunityFixture
	{
		PersonalUICommunity::FEnv Env;
		FPersonalUICommunitySnapshot Snap;
		TArray<FPersonalUIConfirmForm> Asked;
		TFunction<void(const FString&)> Answer;
		TArray<int32> Swears, Breaks, Dismisses, Recruits, Leaders, RemovedFriends;
		TArray<TPair<FString, bool>> Creates;
		TArray<bool> Quits, Openness;
		TArray<TPair<int32, bool>> Options;
		TArray<FString> AddedFriends, Tells, Updates;
		TArray<FSquelchSent> Squelches;
		TFunction<void(const FString&)> TellHook;

		explicit FCommunityFixture(const TCHAR* Name)
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUICommunity") / (FString(Name) + TEXT(".windows.json")));
			Env.Chat = [](const FString&) {};
			Env.Ask = [this](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
			{
				Asked.Add(Form);
				Answer = OnAnswer;
				return true;
			};
			Env.SendSwear = [this](int32 G) { Swears.Add(G); };
			Env.SendBreak = [this](int32 G) { Breaks.Add(G); };
			Env.SendCreate = [this](const FString& N, bool bShare) { Creates.Add({N, bShare}); };
			Env.SendQuit = [this](bool bDisband) { Quits.Add(bDisband); };
			Env.SendDismiss = [this](int32 G) { Dismisses.Add(G); };
			Env.SendRecruit = [this](int32 G) { Recruits.Add(G); };
			Env.SendLeader = [this](int32 G) { Leaders.Add(G); };
			Env.SendOpenness = [this](bool bOpen) { Openness.Add(bOpen); };
			Env.SendOption = [this](int32 O, bool bOn)
			{
				// The client keeps the option as it sends it.
				Options.Add({O, bOn});
				Snap.Options.Add(O, bOn);
				Push();
			};
			Env.SendAddFriend = [this](const FString& N) { AddedFriends.Add(N); };
			Env.SendRemoveFriend = [this](int32 G) { RemovedFriends.Add(G); };
			Env.SendSquelch = [this](bool bAccount, bool bOn, int32 G, const FString& N) { Squelches.Add({bAccount, bOn, G, N}); };
			Env.StartTell = [this](const FString& T) { Tells.Add(T); if (TellHook) TellHook(T); };
			Env.SendUpdateRequest = [this](bool bAllegiance, bool bOpen) { Updates.Add(FString::Printf(TEXT("%s %s"), bAllegiance ? TEXT("allegiance") : TEXT("fellowship"), bOpen ? TEXT("on") : TEXT("off"))); };
			PersonalUICommunity::ResetForTests();
			PersonalUICommunity::SetEnvForTests(&Env);
			Snap = Base();
			Push();
		}
		~FCommunityFixture()
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUICommunity::Tick(0.f);
			PersonalUICommunity::SetEnvForTests(nullptr);
			PersonalUICommunity::SetSnapshotForTests(nullptr);
			PersonalUICommunity::ResetForTests();
			SPersonalUICommunityPage::SetLabelsForTests(FString());
			PersonalUIControls::SetListInPlaceForTests(false);
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
		}

		void Push()
		{
			PersonalUICommunity::SetSnapshotForTests(&Snap);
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

		int32 Sends() const
		{
			return Swears.Num() + Breaks.Num() + Dismisses.Num() + Recruits.Num() + Leaders.Num() + RemovedFriends.Num() + Creates.Num() + Quits.Num() + Openness.Num()
				+ AddedFriends.Num() + Squelches.Num();
		}
	};

	int32 Section()
	{
		return PersonalUIMenu::FindSection(TEXT("Community"));
	}

	TSharedPtr<SPersonalUICommunityPage> PageOf(const FString& Id)
	{
		TSharedPtr<SPersonalUICommunityPage> Found;
		for (const TSharedRef<SPersonalUICommunityPage>& P : PersonalUICommunity::Pages())
		{
			if (P->GetWindowId() == Id)
			{
				Found = P;
			}
		}
		return Found;
	}

	FString Open(EPersonalUICommunityPage Page, bool bNew = true)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		if (bNew || Front.IsEmpty())
		{
			return PersonalUIMenu::OpenNew(Section(), int32(Page), Front, TEXT("test"));
		}
		PersonalUIMenu::Show(Front, Section(), int32(Page), TEXT("test"));
		return Front;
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

	TSharedPtr<STextBlock> TextBlockOf(const TSharedPtr<SWidget>& W)
	{
		if (!W)
		{
			return nullptr;
		}
		if (W->GetType() == FName(TEXT("STextBlock")))
		{
			return StaticCastSharedPtr<STextBlock>(W);
		}
		FChildren* Children = W->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			if (const TSharedPtr<STextBlock> T = TextBlockOf(Children->GetChildAt(I)))
			{
				return T;
			}
		}
		return nullptr;
	}

	FLinearColor ColorOf(const TSharedPtr<SWidget>& W)
	{
		const TSharedPtr<STextBlock> T = TextBlockOf(W);
		return T ? T->GetColorAndOpacity().GetSpecifiedColor() : FLinearColor::Transparent;
	}

	/** Each button: + available, ~ waiting, - not available. */
	FString States(const SPersonalUICommunityPage& P)
	{
		TArray<FString> Out;
		for (const FString& Word : P.GetButtonWords())
		{
			const TSharedPtr<SPersonalUIButton> B = P.GetButton(Word);
			Out.Add(Word + (B && B->CanAct() ? TEXT("+") : B && B->IsEnabled() ? TEXT("~") : TEXT("-")));
		}
		return FString::Join(Out, TEXT(" "));
	}

	FString RowTexts(const SPersonalUICommunityPage& P)
	{
		TArray<FString> Out;
		for (int32 I = 0; I < P.GetRowIds().Num(); ++I)
		{
			TArray<FString> Cells;
			for (const TSharedPtr<SWidget>& C : P.GetRowCells(I))
			{
				Cells.Add(TextOf(C));
			}
			Out.Add(FString::Join(Cells, TEXT("|")));
		}
		return Join(Out);
	}

	void Click(const TSharedPtr<SPersonalUIButton>& B)
	{
		if (B)
		{
			B->Click();
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Logic (-nullrhi)

// Retail's words, titles, shares and order, and each button's rule.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICommunityModelTest, "ACE.Personal.UI.Community.Model",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICommunityModelTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICommunityTests;
	using namespace PersonalUICommunityModel;
	// Allegiance.
	TestEqual(TEXT("Title: Viamontian man, rank 1"), TitledName(TEXT("Name"), 1, 4, 1), FString(TEXT("Squire Name")));
	TestEqual(TEXT("Title: Aluvian woman, rank 3"), TitledName(TEXT("Name"), 3, 1, 2), FString(TEXT("Baroness Name")));
	TestEqual(TEXT("Title: rank 0 has none"), TitledName(TEXT("Name"), 0, 1, 1), FString(TEXT("Name")));
	FPersonalUIAllegiance A;
	A.Title = TEXT("Squire");
	A.ShownRank = 3;
	A.Followers = 1258;
	TestEqual(TEXT("Rank line"), RankLine(A), FString(TEXT("Rank: Squire [3] · Followers: 1,258")));
	TestEqual(TEXT("Rank line without a title (no allegiance)"), RankLine(FPersonalUIAllegiance()), FString(TEXT("Rank: [0] · Followers: 0")));
	TestEqual(TEXT("Followers"), FollowersText(1) + TEXT("|") + FollowersText(258), FString(TEXT("1 Follower|258 Followers")));
	TestEqual(TEXT("XP Produced"), XPText(1200), FString(TEXT("XP Produced: 1,200")));
	// v178: allegiance XP is int64 (over 2^31 showed as negative).
	TestEqual(TEXT("XP Produced over 2^31"), XPText(3000000000LL), FString(TEXT("XP Produced: 3,000,000,000")));
	FPersonalUICommunitySnapshot S = Base();
	AddAllegiance(S);
	TestFalse(TEXT("Swear: not with a patron"), CanSwear(S));
	S.Allegiance.PatronGuid = 0;
	TestFalse(TEXT("Swear: not with nothing selected in the world"), CanSwear(S));
	S.Target = {OtherPlayer, TEXT("Other Player"), true};
	TestTrue(TEXT("Swear: no patron, another player selected"), CanSwear(S));
	for (const int32 T : {PlayerGuid, MonarchGuid, VassalOne})
	{
		S.Target = {T, TEXT("X"), true};
		TestFalse(FString::Printf(TEXT("Swear: not to 0x%08X (oneself, the monarch, a vassal)"), T), CanSwear(S));
	}
	S.Target = {OtherPlayer, TEXT("A Drudge"), false};
	TestFalse(TEXT("Swear: not to a creature"), CanSwear(S));
	TestFalse(TEXT("Break: not without a patron"), CanBreak(S));
	S.Allegiance.PatronGuid = PatronGuid;
	TestTrue(TEXT("Break: with a patron"), CanBreak(S));
	TestTrue(TEXT("Kick: a selected vassal"), CanKick(S, VassalOne));
	TestFalse(TEXT("Kick: nothing selected, or not a vassal"), CanKick(S, 0) || CanKick(S, PatronGuid));
	TestEqual(TEXT("Break's text"), BreakText(TEXT("Patron Name")), FString(TEXT("Break allegiance with Patron Name?")));
	const FPersonalUIConfirmForm Break = PersonalUICommunity::BreakForm(TEXT("Patron Name"));
	TestEqual(TEXT("Break's question"), Break.Title + TEXT("|") + Break.Text + TEXT("|") + Join(Break.Buttons) + TEXT("|") + Break.Cancel,
		FString(TEXT("Break Allegiance|Break allegiance with <Name>Patron Name</>?|Cancel, Break|Cancel")));

	// Fellowship.
	auto Costs = [](int32 Level, uint64& Cost) { Cost = Level == 0 ? 0 : uint64(Level) * 100; return Level >= 0; };
	TestEqual(TEXT("Shares: even, three"), Shares(true, true, {100, 50, 10}, Costs), TArray<int32>{60, 60, 60});
	TestEqual(TEXT("Shares: not shared"), Shares(false, true, {100, 50}, Costs), TArray<int32>{0, 0});
	TestEqual(TEXT("Shares: by each level's cost"), Shares(true, false, {100, 300}, Costs), TArray<int32>{25, 75});
	TestEqual(TEXT("Shares: a level's cost unknown"), Shares(true, false, {100, -1}, Costs), TArray<int32>{-1, -1});
	FPersonalUIFellow F = Fellow(1, TEXT("A"), 251, 33);
	TestEqual(TEXT("Level / share"), FellowStats(F), FString(TEXT("251/33%")));
	F.Share = -1;
	TestEqual(TEXT("Level / unknown share"), FellowStats(F), FString(TEXT("251/--")));
	TestEqual(TEXT("Members"), MembersText(1) + TEXT("|") + MembersText(3), FString(TEXT("1 Member|3 Members")));
	TestEqual(TEXT("The name Create sends: trimmed, 32 characters"), FellowshipName(TEXT("  The Fellowship Of The Long Name Here  ")), FString(TEXT("The Fellowship Of The Long Name ")));
	FPersonalUICommunitySnapshot Fs = Base();
	TestTrue(TEXT("Create: not in one"), CanCreate(Fs));
	TestFalse(TEXT("Not in one: no other button"), CanQuit(Fs) || CanOpen(Fs) || CanDisband(Fs) || CanLeader(Fs, FellowTwo) || CanDismiss(Fs, FellowTwo) || CanRecruit(Fs));
	AddFellowship(Fs);
	TestFalse(TEXT("Create: not while in one"), CanCreate(Fs));
	TestTrue(TEXT("Leader: Quit, Open, Disband"), CanQuit(Fs) && CanOpen(Fs) && CanDisband(Fs));
	TestTrue(TEXT("Leader: Leader and Dismiss with another fellow selected"), CanLeader(Fs, FellowTwo) && CanDismiss(Fs, FellowTwo));
	TestFalse(TEXT("Leader: not on oneself or nothing"), CanLeader(Fs, PlayerGuid) || CanDismiss(Fs, PlayerGuid) || CanLeader(Fs, 0));
	TestFalse(TEXT("Recruit: nothing selected in the world"), CanRecruit(Fs));
	Fs.Target = {OtherPlayer, TEXT("Other Player"), true};
	TestTrue(TEXT("Recruit: the leader, another player selected"), CanRecruit(Fs));
	Fs.Target = {FellowTwo, TEXT("Fellow Two"), true};
	TestFalse(TEXT("Recruit: not a fellow"), CanRecruit(Fs));
	Fs.Target = {OtherPlayer, TEXT("Other Player"), true};
	while (Fs.Fellowship.Fellows.Num() < 9)
	{
		Fs.Fellowship.Fellows.Add(Fellow(0x50000100 + Fs.Fellowship.Fellows.Num(), TEXT("More"), 10, 10));
	}
	TestFalse(TEXT("Recruit: not with nine"), CanRecruit(Fs));
	Fs.Fellowship.Fellows.SetNum(3);
	TestEqual(TEXT("Quit as the leader: the lead goes to the first other fellow"), QuitHandOver(Fs), FellowTwo);
	TestEqual(TEXT("Open's word: closed"), OpenWord(Fs), FString(TEXT("Open")));
	Fs.Fellowship.bOpen = true;
	TestEqual(TEXT("Open's word: open (retail's Close)"), OpenWord(Fs), FString(TEXT("Close")));
	Fs.Fellowship.LeaderGuid = FellowTwo;
	TestTrue(TEXT("Not the leader: Quit"), CanQuit(Fs));
	TestFalse(TEXT("Not the leader: no Leader, Open, Dismiss, Disband"), CanLeader(Fs, FellowThree) || CanOpen(Fs) || CanDismiss(Fs, FellowThree) || CanDisband(Fs));
	TestTrue(TEXT("Not the leader: Recruit in an open fellowship"), CanRecruit(Fs));
	Fs.Fellowship.bOpen = false;
	TestFalse(TEXT("Not the leader: no Recruit in a closed one"), CanRecruit(Fs));
	TestEqual(TEXT("Quit, not the leader: no hand-over"), QuitHandOver(Fs), 0);

	// Friends and Squelch.
	FPersonalUICommunitySnapshot Fr = Base();
	AddFriends(Fr);
	TArray<FString> Order;
	for (const FPersonalUIFriend& E : Fr.Friends)
	{
		Order.Add(E.Name);
	}
	TestEqual(TEXT("Friends: online first, then by name"), Join(Order), FString(TEXT("Anna, Zed, Bob")));
	TestTrue(TEXT("Send Tell: an online friend selected"), CanTell(Fr, Anna));
	TestFalse(TEXT("Send Tell: not an offline friend, not nothing"), CanTell(Fr, Bob) || CanTell(Fr, 0));
	TestTrue(TEXT("Remove: any friend selected"), CanRemoveFriend(Fr, Bob));
	TestFalse(TEXT("Remove: nothing selected"), CanRemoveFriend(Fr, 0));
	TestEqual(TEXT("Send Tell's text"), TellText(TEXT("Anna")), FString(TEXT("/tell Anna, ")));
	const FPersonalUIConfirmForm Remove = PersonalUICommunity::RemoveFriendForm(TEXT("Anna"));
	TestEqual(TEXT("Remove's question"), Remove.Title + TEXT("|") + Remove.Text + TEXT("|") + Join(Remove.Buttons),
		FString(TEXT("Remove Friend|Remove <Name>Anna</> from your friends?|Cancel, Remove")));
	TestTrue(TEXT("Add: under 50 friends"), CanAddFriend(Fr));
	while (Fr.Friends.Num() < 50)
	{
		Fr.Friends.Add({0x50000200 + Fr.Friends.Num(), TEXT("More"), false});
	}
	TestFalse(TEXT("Add: not with 50"), CanAddFriend(Fr));
	FPersonalUICommunitySnapshot Sq = Base();
	AddSquelches(Sq);
	TestEqual(TEXT("Squelch: by name"), Sq.Squelches[0].Name + TEXT("|") + Sq.Squelches[1].Name, FString(TEXT("Account Name|Spammer")));
	TestTrue(TEXT("Squelch's Remove: the entry by its id and name"), CanRemoveSquelch(Sq, 0, TEXT("Account Name")) && CanRemoveSquelch(Sq, CharSquelch, TEXT("Spammer")));
	TestFalse(TEXT("Squelch's Remove: not another id or nothing"), CanRemoveSquelch(Sq, CharSquelch, TEXT("Account Name")) || CanRemoveSquelch(Sq, 0, FString()));
	TestTrue(TEXT("Squelch: under 50"), CanSquelch(Sq));
	TestEqual(TEXT("A typed name is trimmed"), Typed(TEXT("  Testgoon ")), FString(TEXT("Testgoon")));
	TestEqual(TEXT("Retail's tabs"), FString::Printf(TEXT("%d %d %d %d %d"), PersonalUICommunity::PageForRetailTab(TEXT("AllegiancePage")),
		PersonalUICommunity::PageForRetailTab(TEXT("FellowshipPage")), PersonalUICommunity::PageForRetailTab(TEXT("FriendsPage")),
		PersonalUICommunity::PageForRetailTab(TEXT("SquelchPage")), PersonalUICommunity::PageForRetailTab(TEXT(""))), FString(TEXT("0 1 2 3 -1")));
	return true;
}

// The Allegiance page: every value, no allegiance, Swear, Break (the question) and Kick, the option, the server's updates.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICommunityAllegianceTest, "ACE.Personal.UI.Community.Allegiance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICommunityAllegianceTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICommunityTests;
	FCommunityFixture F(TEXT("Allegiance"));
	AddAllegiance(F.Snap);
	F.Push();
	const FString Id = Open(EPersonalUICommunityPage::Allegiance);
	PersonalUICommunity::Tick(0.f);
	TSharedPtr<SPersonalUICommunityPage> P = PageOf(Id);
	if (!TestTrue(TEXT("The Allegiance page"), P.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("The server is asked for the allegiance's updates while it shows"), Join(F.Updates), FString(TEXT("allegiance on")));
	TestEqual(TEXT("Name and rank line"), Join(P->GetTextStrings()), FString(TEXT("Test Allegiance, Rank: Squire [3] · Followers: 2")));
	TestEqual(TEXT("Headings"), Join(P->GetHeadingTexts()), FString(TEXT("Monarch, Patron, Vassals")));
	TestEqual(TEXT("Monarch's row: the titled name, the followers"), P->GetMonarchRow() ? TextOf(P->GetMonarchRow()->GetLabelBox()) + TEXT("|") + TextOf(P->GetMonarchRow()->GetValueBox()) : FString(),
		FString(TEXT("King Monarch Name|1,258 Followers")));
	TestEqual(TEXT("Patron's row: the name, the title"), P->GetPatronRow() ? TextOf(P->GetPatronRow()->GetLabelBox()) + TEXT("|") + TextOf(P->GetPatronRow()->GetValueBox()) : FString(),
		FString(TEXT("Patron Name|Baron")));
	TestEqual(TEXT("Vassals with XP Produced"), RowTexts(*P), FString(TEXT("Yeoman Vassal One|XP Produced: 1,200, Vassal Two|XP Produced: 0")));
	TestEqual(TEXT("Nothing selected when the page opens: Swear (a patron), Kick (no vassal) not available; Break available"), States(*P), FString(TEXT("Swear- Break+ Kick-")));
	P->ClickRow(1);
	TestEqual(TEXT("A vassal selected: Kick available"), States(*P), FString(TEXT("Swear- Break+ Kick+")));
	// 2026-11-28: Kick asks first, with retail's question (the DAT's text, or its copy without the DAT files); No sends nothing.
	Click(P->GetButton(TEXT("Kick")));
	if (TestEqual(TEXT("Kick asks"), F.Asked.Num(), 1))
	{
		TestEqual(TEXT("Kick's question: retail's text, No and Yes"), F.Asked[0].Title + TEXT("|") + F.Asked[0].Text + TEXT("|") + FString::Join(F.Asked[0].Buttons, TEXT(",")),
			FString(TEXT("Kick Vassal|Are you sure you wish to kick <Name>Vassal Two</> from your allegiance?|No,Yes")));
	}
	TestEqual(TEXT("Kick: nothing sent before the answer"), F.Breaks.Num(), 0);
	F.Reply(TEXT("No"));
	TestEqual(TEXT("Kick, No: nothing sent"), F.Breaks.Num(), 0);
	Click(P->GetButton(TEXT("Kick")));
	F.Reply(TEXT("Yes"));
	TestEqual(TEXT("Kick, Yes: retail's break with the vassal"), F.Breaks, TArray<int32>{VassalTwo});
	F.Asked.Reset();
	Click(P->GetButton(TEXT("Break")));
	if (TestEqual(TEXT("Break asks"), F.Asked.Num(), 1))
	{
		TestEqual(TEXT("Break's question"), F.Asked[0].Title + TEXT("|") + F.Asked[0].Text, FString(TEXT("Break Allegiance|Break allegiance with <Name>Patron Name</>?")));
	}
	TestTrue(TEXT("The question is open"), PersonalUICommunity::IsQuestionOpen());
	Click(P->GetButton(TEXT("Break")));
	TestEqual(TEXT("A second Break while it is open asks nothing more"), F.Asked.Num(), 1);
	F.Reply(TEXT("Cancel"));
	TestEqual(TEXT("Cancel: nothing sent"), F.Breaks.Num(), 1);
	TestFalse(TEXT("Cancel closes the question"), PersonalUICommunity::IsQuestionOpen());
	Click(P->GetButton(TEXT("Break")));
	PersonalUICommunity::AnswerQuestion(TEXT("escape"));
	TestEqual(TEXT("Escape: nothing sent"), F.Breaks.Num(), 1);
	Click(P->GetButton(TEXT("Break")));
	F.Reply(TEXT("Break"));
	TestEqual(TEXT("Break: retail's break with the patron"), F.Breaks, (TArray<int32>{VassalTwo, PatronGuid}));
	// Swear: no patron, another player selected in the world.
	F.Snap.Allegiance.PatronGuid = 0;
	F.Snap.Allegiance.bPatronRow = false;
	F.Snap.Target = {OtherPlayer, TEXT("Other Player"), true};
	F.Push();
	TestEqual(TEXT("No patron, a player selected: Swear available, Break not"), States(*P), FString(TEXT("Swear+ Break- Kick+")));
	TestTrue(TEXT("The patron's heading and row are gone"), !P->GetPatronRow() && !P->GetHeadingTexts().Contains(TEXT("Patron")));
	TestEqual(TEXT("The selected vassal stays selected"), PersonalUICommunity::SelectedVassal(Id), VassalTwo);
	const int32 Asked = F.Asked.Num();
	Click(P->GetButton(TEXT("Swear")));
	if (TestEqual(TEXT("Swear asks"), F.Asked.Num(), Asked + 1))
	{
		TestEqual(TEXT("Swear's question: retail's text, No and Yes"), F.Asked.Last().Title + TEXT("|") + F.Asked.Last().Text + TEXT("|") + FString::Join(F.Asked.Last().Buttons, TEXT(",")),
			FString(TEXT("Swear Allegiance|Do you wish to swear to <Name>Other Player</>?|No,Yes")));
	}
	F.Reply(TEXT("No"));
	TestEqual(TEXT("Swear, No: nothing sent"), F.Swears.Num(), 0);
	Click(P->GetButton(TEXT("Swear")));
	PersonalUICommunity::AnswerQuestion(TEXT("escape"));
	TestEqual(TEXT("Swear, Escape: nothing sent"), F.Swears.Num(), 0);
	Click(P->GetButton(TEXT("Swear")));
	F.Reply(TEXT("Yes"));
	TestEqual(TEXT("Swear, Yes: to the player selected in the world"), F.Swears, TArray<int32>{OtherPlayer});
	// Sworn to the monarch: the monarch's heading reads Patron / Monarch.
	F.Snap.Allegiance.PatronGuid = MonarchGuid;
	F.Push();
	TestEqual(TEXT("Sworn to the monarch: Patron / Monarch, no Patron row"), Join(P->GetHeadingTexts()), FString(TEXT("Patron / Monarch, Vassals")));
	// The monarch: no Monarch or Patron.
	F.Snap.Allegiance.MonarchGuid = PlayerGuid;
	F.Snap.Allegiance.PatronGuid = 0;
	F.Snap.Allegiance.bMonarchRow = false;
	F.Push();
	TestTrue(TEXT("The monarch: no Monarch or Patron rows"), !P->GetMonarchRow() && !P->GetPatronRow() && Join(P->GetHeadingTexts()) == TEXT("Vassals"));
	// No allegiance: retail's page shows the empty name, the rank line with rank 0 and no title, Vassals over an empty list.
	F.Snap.Allegiance = FPersonalUIAllegiance();
	F.Snap.Target = FPersonalUIWorldTarget();
	F.Push();
	TestEqual(TEXT("No allegiance: no name, the rank line"), Join(P->GetTextStrings()), FString(TEXT(", Rank: [0] · Followers: 0")));
	TestEqual(TEXT("No allegiance: Vassals over an empty list"), Join(P->GetHeadingTexts()) + TEXT("|") + FString::FromInt(P->GetRowIds().Num()), FString(TEXT("Vassals|0")));
	TestEqual(TEXT("No allegiance, nothing selected in the world: no button"), States(*P), FString(TEXT("Swear- Break- Kick-")));
	F.Snap.Target = {OtherPlayer, TEXT("Other Player"), true};
	F.Push();
	TestEqual(TEXT("No allegiance, a player selected: Swear"), States(*P), FString(TEXT("Swear+ Break- Kick-")));
	// The option follows both ways.
	const TSharedPtr<SPersonalUICheck> Ignore = P->GetCheck(PersonalUICommunityOption::IgnoreAllegianceRequests);
	if (TestTrue(TEXT("Ignore Allegiance Requests"), Ignore.IsValid()))
	{
		TestFalse(TEXT("Off as the character's option"), Ignore->IsChecked());
		Ignore->Click();
		TestTrue(TEXT("A click sets the option"), F.Options.Num() == 1 && F.Options[0] == TPair<int32, bool>(PersonalUICommunityOption::IgnoreAllegianceRequests, true));
		TestTrue(TEXT("The check box follows the option"), Ignore->IsChecked());
		F.Snap.Options.Add(PersonalUICommunityOption::IgnoreAllegianceRequests, false);
		F.Push();
		TestFalse(TEXT("The option changed elsewhere: the check box follows"), Ignore->IsChecked());
	}
	P.Reset();
	PersonalUIMenu::Close(Id, TEXT("test"));
	PersonalUICommunity::Tick(0.f);
	TestEqual(TEXT("The page closed: the updates are stopped"), Join(F.Updates), FString(TEXT("allegiance on, allegiance off")));
	return true;
}

// The Fellowship page: its two forms, Create (waiting, Enter), the six buttons' rules and sends, fellows joining and leaving.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICommunityFellowshipTest, "ACE.Personal.UI.Community.Fellowship",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICommunityFellowshipTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICommunityTests;
	FCommunityFixture F(TEXT("Fellowship"));
	F.Snap.Options.Add(PersonalUICommunityOption::ShareFellowshipXP, true);
	F.Push();
	const FString Id = Open(EPersonalUICommunityPage::Fellowship);
	PersonalUICommunity::Tick(0.f);
	TSharedPtr<SPersonalUICommunityPage> P = PageOf(Id);
	if (!TestTrue(TEXT("The Fellowship page"), P.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The server is asked for the fellowship's updates"), F.Updates.Contains(TEXT("fellowship on")));
	TestFalse(TEXT("Not in one: that form"), P->IsInFellowshipForm());
	TestEqual(TEXT("Not in one: retail's two texts"), Join(P->GetTextStrings()), FString(TEXT("You do not belong to a fellowship., To create a fellowship, enter a name in the box below, then click Create Fellowship. Once you've created a fellowship, you can start recruiting members.")));
	TestEqual(TEXT("Not in one: the label"), Join(P->GetLabelTexts()), FString(TEXT("Fellowship Name")));
	TestEqual(TEXT("The four options in retail's order"), P->GetCheckOptions(), (TArray<int32>{PersonalUICommunityOption::IgnoreFellowshipRequests,
		PersonalUICommunityOption::AutoAcceptFellowshipRequests, PersonalUICommunityOption::ShareFellowshipXP, PersonalUICommunityOption::ShareFellowshipLoot}));
	TestEqual(TEXT("Create waits while the name is empty"), States(*P), FString(TEXT("Create Fellowship~")));
	Click(P->GetButton(TEXT("Create Fellowship")));
	TestEqual(TEXT("A waiting Create sends nothing"), F.Creates.Num(), 0);
	P->GetField()->SetText(FText::FromString(TEXT("  Test Fellows ")));
	TestEqual(TEXT("A name typed: Create available"), States(*P), FString(TEXT("Create Fellowship+")));
	Click(P->GetButton(TEXT("Create Fellowship")));
	TestTrue(TEXT("Create: the trimmed name and the Share Experience option"), F.Creates.Num() == 1 && F.Creates[0].Key == TEXT("Test Fellows") && F.Creates[0].Value);
	TestEqual(TEXT("Create asks nothing"), F.Asked.Num(), 0);

	// In one: the page switches form.
	AddFellowship(F.Snap);
	F.Push();
	TestTrue(TEXT("In one: that form"), P->IsInFellowshipForm());
	TestEqual(TEXT("Name and member count"), Join(P->GetTextStrings()), FString(TEXT("Test Fellows, 3 Members")));
	TestEqual(TEXT("Heading"), Join(P->GetHeadingTexts()), FString(TEXT("Fellows")));
	TestEqual(TEXT("The fellows: name and level / share"), RowTexts(*P), FString(TEXT("Player Name|251/33%, Fellow Two|240/33%, Fellow Three|275/33%")));
	TestEqual(TEXT("The leader, nothing selected: Quit, Open, Disband"), States(*P), FString(TEXT("Leader- Quit+ Open+ Recruit- Dismiss- Disband+")));
	P->ClickRow(0);
	TestEqual(TEXT("Oneself selected: no Leader or Dismiss"), States(*P), FString(TEXT("Leader- Quit+ Open+ Recruit- Dismiss- Disband+")));
	P->ClickRow(1);
	TestEqual(TEXT("Another fellow selected: Leader and Dismiss"), States(*P), FString(TEXT("Leader+ Quit+ Open+ Recruit- Dismiss+ Disband+")));
	Click(P->GetButton(TEXT("Leader")));
	Click(P->GetButton(TEXT("Dismiss")));
	TestEqual(TEXT("Leader: the selected fellow"), F.Leaders, TArray<int32>{FellowTwo});
	TestEqual(TEXT("Dismiss: the selected fellow"), F.Dismisses, TArray<int32>{FellowTwo});
	Click(P->GetButton(TEXT("Open")));
	TestEqual(TEXT("Open: the fellowship opened"), F.Openness, TArray<bool>{true});
	F.Snap.Fellowship.bOpen = true;
	F.Push();
	TestEqual(TEXT("Open: retail's word Close while open"), P->GetButton(TEXT("Open")) ? P->GetButton(TEXT("Open"))->GetText().ToString() : FString(), FString(TEXT("Close")));
	Click(P->GetButton(TEXT("Open")));
	TestEqual(TEXT("Close: the fellowship closed"), F.Openness, (TArray<bool>{true, false}));
	F.Snap.Target = {OtherPlayer, TEXT("Other Player"), true};
	F.Push();
	TestTrue(TEXT("Another player selected in the world: Recruit"), P->GetButton(TEXT("Recruit")) && P->GetButton(TEXT("Recruit"))->CanAct());
	Click(P->GetButton(TEXT("Recruit")));
	TestEqual(TEXT("Recruit: the player selected in the world"), F.Recruits, TArray<int32>{OtherPlayer});
	Click(P->GetButton(TEXT("Quit")));
	TestEqual(TEXT("Quit as the leader: the lead first to the first other fellow"), F.Leaders, (TArray<int32>{FellowTwo, FellowTwo}));
	TestEqual(TEXT("Quit: retail's quit"), F.Quits, TArray<bool>{false});
	Click(P->GetButton(TEXT("Disband")));
	TestEqual(TEXT("Disband: retail's quit with disband"), F.Quits, (TArray<bool>{false, true}));
	TestEqual(TEXT("No fellowship button asks"), F.Asked.Num(), 0);
	// Not the leader.
	F.Snap.Fellowship.LeaderGuid = FellowTwo;
	F.Snap.Fellowship.bOpen = false;
	F.Push();
	TestEqual(TEXT("Not the leader: only Quit (Recruit only when open)"), States(*P), FString(TEXT("Leader- Quit+ Open- Recruit- Dismiss- Disband-")));
	const int32 LeadersBefore = F.Leaders.Num();
	Click(P->GetButton(TEXT("Quit")));
	TestEqual(TEXT("Quit, not the leader: no hand-over"), F.Leaders.Num(), LeadersBefore);
	// Fellows join and leave; vitals change.
	F.Snap.Fellowship.Fellows.Add(Fellow(0x50000033, TEXT("Fellow Four"), 100, 25));
	F.Push();
	TestEqual(TEXT("A fellow joins: four rows, 4 Members"), FString::FromInt(P->GetRowIds().Num()) + TEXT("|") + Join(P->GetTextStrings()), FString(TEXT("4|Test Fellows, 4 Members")));
	TestEqual(TEXT("The selection stays"), PersonalUICommunity::SelectedFellow(Id), FellowTwo);
	F.Snap.Fellowship.Fellows.RemoveAt(1);
	F.Push();
	TestEqual(TEXT("A fellow leaves: three rows"), RowTexts(*P), FString(TEXT("Player Name|251/33%, Fellow Three|275/33%, Fellow Four|100/25%")));
	const TArray<TSharedPtr<SPersonalUIVitalBar>> Bars = P->GetBars(1);
	if (TestEqual(TEXT("Three bars per fellow"), Bars.Num(), 3))
	{
		const TSharedPtr<SWidget> Row = P->GetRow(1);
		F.Snap.Fellowship.Fellows[1].Health = 125;
		F.Snap.Fellowship.Fellows[1].Mana = 0;
		F.Push();
		TestTrue(TEXT("Vitals change without a rebuild"), P->GetRow(1) == Row);
		TestEqual(TEXT("The numbers"), Bars[0]->GetText() + TEXT(" ") + Bars[1]->GetText() + TEXT(" ") + Bars[2]->GetText(), FString(TEXT("125/500 600/600 0/400")));
		TestTrue(TEXT("The shares"), FMath::IsNearlyEqual(Bars[0]->GetShare(), 0.25f) && FMath::IsNearlyEqual(Bars[1]->GetShare(), 1.f) && Bars[2]->GetShare() == 0.f);
		TestEqual(TEXT("The pieces"), SPersonalUIVitalBar::PieceName(0, false).ToString() + TEXT(" ") + SPersonalUIVitalBar::PieceName(2, true).ToString(),
			FString(TEXT("meter_vital_sm_health_empty meter_vital_sm_mana_full")));
	}
	// Left the fellowship: back to the first form.
	F.Snap.Fellowship = FPersonalUIFellowship();
	F.Push();
	TestFalse(TEXT("Left it: the not-in-one form again"), P->IsInFellowshipForm());
	// The options follow both ways.
	const TSharedPtr<SPersonalUICheck> Loot = P->GetCheck(PersonalUICommunityOption::ShareFellowshipLoot);
	if (TestTrue(TEXT("Share Fellowship Loot"), Loot.IsValid()))
	{
		Loot->Click();
		TestTrue(TEXT("A click sets the option and the box follows"), F.Options.Num() == 1 && F.Options[0].Key == PersonalUICommunityOption::ShareFellowshipLoot && F.Options[0].Value && Loot->IsChecked());
		F.Snap.Options.Add(PersonalUICommunityOption::ShareFellowshipLoot, false);
		F.Push();
		TestFalse(TEXT("Changed elsewhere: the box follows"), Loot->IsChecked());
	}
	return true;
}

// The Friends and Squelch pages: the lists and their order, the buttons' targets, Send Tell, Remove's question, Add, the squelches.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICommunityFriendsTest, "ACE.Personal.UI.Community.Friends",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICommunityFriendsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICommunityTests;
	FCommunityFixture F(TEXT("Friends"));
	AddFriends(F.Snap);
	AddSquelches(F.Snap);
	F.Push();
	const FString Id = Open(EPersonalUICommunityPage::Friends);
	TSharedPtr<SPersonalUICommunityPage> P = PageOf(Id);
	if (!TestTrue(TEXT("The Friends page"), P.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("Friends in retail's order with their status"), RowTexts(*P), FString(TEXT("Anna|Online, Zed|Online, Bob|Offline")));
	TestTrue(TEXT("Online in green; an offline friend's name and status muted"), ColorOf(P->GetRowCells(0)[1]).Equals(FLinearColor::FromSRGBColor(FColor(0x79, 0xD2, 0x79)), 0.01f)
		&& ColorOf(P->GetRowCells(2)[0]).Equals(PersonalUIText::InkMuted(), 0.01f) && ColorOf(P->GetRowCells(2)[1]).Equals(PersonalUIText::InkMuted(), 0.01f)
		&& ColorOf(P->GetRowCells(0)[0]).Equals(PersonalUIText::Ink(), 0.01f));
	TestEqual(TEXT("Nothing selected: no name; Send Tell and Remove not available; Add waits"), States(*P) + TEXT("|") + Join(P->GetHeadingTexts()), FString(TEXT("Send Tell- Remove- Add~|Add a Friend")));
	P->ClickRow(2);
	TestEqual(TEXT("An offline friend: Remove only"), States(*P) + TEXT("|") + Join(P->GetHeadingTexts()), FString(TEXT("Send Tell- Remove+ Add~|Bob, Add a Friend")));
	P->ClickRow(0);
	TestEqual(TEXT("An online friend: Send Tell and Remove"), States(*P) + TEXT("|") + Join(P->GetHeadingTexts()), FString(TEXT("Send Tell+ Remove+ Add~|Anna, Add a Friend")));
	Click(P->GetButton(TEXT("Send Tell")));
	TestEqual(TEXT("Send Tell: /tell <name>, in the chat input"), Join(F.Tells), FString(TEXT("/tell Anna, ")));
	TestEqual(TEXT("Send Tell asks nothing"), F.Asked.Num(), 0);
	Click(P->GetButton(TEXT("Remove")));
	if (TestEqual(TEXT("Remove asks"), F.Asked.Num(), 1))
	{
		TestEqual(TEXT("Remove's question"), F.Asked[0].Title + TEXT("|") + F.Asked[0].Text + TEXT("|") + Join(F.Asked[0].Buttons), FString(TEXT("Remove Friend|Remove <Name>Anna</> from your friends?|Cancel, Remove")));
	}
	F.Reply(TEXT("Cancel"));
	TestEqual(TEXT("Cancel: nothing sent"), F.RemovedFriends.Num(), 0);
	Click(P->GetButton(TEXT("Remove")));
	PersonalUICommunity::AnswerQuestion(TEXT("close"));
	TestEqual(TEXT("Closed: nothing sent"), F.RemovedFriends.Num(), 0);
	Click(P->GetButton(TEXT("Remove")));
	F.Reply(TEXT("Remove"));
	TestEqual(TEXT("Remove: retail's remove"), F.RemovedFriends, TArray<int32>{Anna});
	P->GetField()->SetText(FText::FromString(TEXT(" Testgoon ")));
	TestTrue(TEXT("A name typed: Add available"), P->GetButton(TEXT("Add"))->CanAct());
	Click(P->GetButton(TEXT("Add")));
	TestEqual(TEXT("Add: the trimmed name"), Join(F.AddedFriends), FString(TEXT("Testgoon")));
	TestTrue(TEXT("Add: the field is emptied"), P->GetField()->GetText().IsEmpty());
	const TSharedPtr<SPersonalUICheck> Offline = P->GetCheck(PersonalUICommunityOption::AppearOffline);
	if (TestTrue(TEXT("Appear Offline"), Offline.IsValid()))
	{
		Offline->Click();
		TestTrue(TEXT("Appear Offline: retail's option, followed"), F.Options.Num() == 1 && F.Options[0].Key == PersonalUICommunityOption::AppearOffline && Offline->IsChecked());
	}
	// The friend's list changes: the selection stays on the friend.
	F.Snap.Friends.Insert({0x50000044, TEXT("Aaron"), true}, 0);
	F.Push();
	TestEqual(TEXT("A friend added: the selection stays on Anna"), Join(P->GetHeadingTexts()), FString(TEXT("Anna, Add a Friend")));
	while (F.Snap.Friends.Num() < 50)
	{
		F.Snap.Friends.Add({0x50000300 + F.Snap.Friends.Num(), FString::Printf(TEXT("Friend %02d"), F.Snap.Friends.Num()), false});
	}
	F.Push();
	P->GetField()->SetText(FText::FromString(TEXT("More")));
	TestFalse(TEXT("50 friends: Add not available"), P->GetButton(TEXT("Add"))->CanAct());
	TestEqual(TEXT("50 friends: 50 rows (the bar shows: the pictures)"), P->GetRowIds().Num(), 50);

	// Squelch.
	PersonalUIMenu::Show(Id, Section(), int32(EPersonalUICommunityPage::Squelch), TEXT("test"));
	P = PageOf(Id);
	if (!TestTrue(TEXT("The Squelch page"), P.IsValid() && P->GetPage() == EPersonalUICommunityPage::Squelch))
	{
		return false;
	}
	TestEqual(TEXT("Squelches by name with their type"), RowTexts(*P), FString(TEXT("Account Name|Account, Spammer|Character")));
	TestEqual(TEXT("Nothing selected: Remove not available; the squelch buttons wait"), States(*P), FString(TEXT("Remove- Squelch Character~ Squelch Account~")));
	TestFalse(TEXT("The list fits: no bar"), P->GetScrollBox() && P->GetScrollBox()->IsNeeded());
	P->ClickRow(0);
	TestEqual(TEXT("An entry selected: its name and Remove"), Join(P->GetHeadingTexts()) + TEXT("|") + States(*P), FString(TEXT("Account Name, Squelch|Remove+ Squelch Character~ Squelch Account~")));
	const int32 Asked = F.Asked.Num();
	Click(P->GetButton(TEXT("Remove")));
	TestTrue(TEXT("Remove: the account squelch off, no question"), F.Squelches.Num() == 1 && F.Squelches[0].bAccount && !F.Squelches[0].bOn && F.Squelches[0].Name == TEXT("Account Name") && F.Asked.Num() == Asked);
	P->ClickRow(1);
	Click(P->GetButton(TEXT("Remove")));
	TestTrue(TEXT("Remove: the character squelch off by its id and name"), F.Squelches.Num() == 2 && !F.Squelches[1].bAccount && !F.Squelches[1].bOn && F.Squelches[1].Guid == CharSquelch);
	P->GetField()->SetText(FText::FromString(TEXT("Testgoon")));
	TestEqual(TEXT("A name typed: the squelch buttons available"), States(*P), FString(TEXT("Remove+ Squelch Character+ Squelch Account+")));
	Click(P->GetButton(TEXT("Squelch Character")));
	TestTrue(TEXT("Squelch Character: on, by name (id 0)"), F.Squelches.Num() == 3 && !F.Squelches[2].bAccount && F.Squelches[2].bOn && F.Squelches[2].Guid == 0 && F.Squelches[2].Name == TEXT("Testgoon"));
	TestTrue(TEXT("The field is emptied"), P->GetField()->GetText().IsEmpty());
	P->GetField()->SetText(FText::FromString(TEXT("Testgoon")));
	Click(P->GetButton(TEXT("Squelch Account")));
	TestTrue(TEXT("Squelch Account: on, by name"), F.Squelches.Num() == 4 && F.Squelches[3].bAccount && F.Squelches[3].bOn && F.Squelches[3].Name == TEXT("Testgoon"));
	TestEqual(TEXT("No squelch button asks"), F.Asked.Num(), Asked);
	return true;
}

// The three name fields: the waiting look, Enter acts, keys do not reach the game while typing; Tab and Escape.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICommunityInputsTest, "ACE.Personal.UI.Community.Inputs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICommunityInputsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICommunityTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: the keyboard checks were skipped."));
		return true;
	}
	FCommunityFixture F(TEXT("Inputs"));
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
	const TSharedRef<SBox> Host = SNew(SBox);
	const TSharedRef<SWindow> Window = SNew(SWindow).ClientSize(FVector2D(1000.0, 800.0))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(50.f)[Viewport]]
			+ SVerticalBox::Slot()[Host]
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
	auto Type = [&Slate](const FString& Text)
	{
		for (const TCHAR C : Text)
		{
			const FKey K(*FString::Printf(TEXT("%c"), FChar::ToUpper(C)));
			Slate.ProcessKeyDownEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0));
			Slate.ProcessKeyCharEvent(FCharacterEvent(C, FModifierKeysState(), 0, false));
			Slate.ProcessKeyUpEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0));
		}
	};
	struct FCase
	{
		EPersonalUICommunityPage Page;
		const TCHAR* Button;
		TFunction<FString()> Sent;
	};
	const FCase Cases[] = {
		{EPersonalUICommunityPage::Fellowship, TEXT("Create Fellowship"), [&F] { return F.Creates.Num() ? F.Creates.Last().Key : FString(); }},
		{EPersonalUICommunityPage::Friends, TEXT("Add"), [&F] { return F.AddedFriends.Num() ? F.AddedFriends.Last() : FString(); }},
		{EPersonalUICommunityPage::Squelch, TEXT("Squelch Character"), [&F] { return F.Squelches.Num() ? F.Squelches.Last().Name + (F.Squelches.Last().bAccount ? TEXT(" (account)") : TEXT(" (character)")) : FString(); }},
	};
	for (const FCase& C : Cases)
	{
		const TSharedRef<SPersonalUICommunityPage> P = PersonalUICommunity::MakePage(TEXT("InputsTest"), C.Page);
		Host->SetContent(P);
		Window->SlatePrepass(1.f);
		const TSharedPtr<SPersonalUIButton> B = P->GetButton(C.Button);
		if (!TestTrue(FString(C.Button) + TEXT(": the field and the button"), P->GetField().IsValid() && B.IsValid()))
		{
			continue;
		}
		TestTrue(FString(C.Button) + TEXT(": waits while the field is empty"), B->IsEnabled() && !B->CanAct());
		Slate.SetAllUserFocusToGameViewport();
		const int32 Before = Game->Keys;
		Key(EKeys::W);
		TestEqual(FString(C.Button) + TEXT(": the game gets keys before typing"), Game->Keys, Before + 1);
		P->GetField()->BeginEditing();
		Type(TEXT("wasd"));
		TestEqual(FString(C.Button) + TEXT(": the typed keys go to the field"), P->GetField()->GetText().ToString(), FString(TEXT("wasd")));
		TestEqual(FString(C.Button) + TEXT(": the game gets none of them"), Game->Keys, Before + 1);
		TestTrue(FString(C.Button) + TEXT(": the game's text check sees the field"), ACEInputBindings::IsTextEntryFocused());
		TestTrue(FString(C.Button) + TEXT(": a name typed, the button is available"), B->CanAct());
		Key(EKeys::Enter);
		TestEqual(FString(C.Button) + TEXT(": Enter acts as the button"), C.Sent(), FString(C.Page == EPersonalUICommunityPage::Squelch ? TEXT("wasd (character)") : TEXT("wasd")));
		TestFalse(FString(C.Button) + TEXT(": Enter ends typing"), P->GetField()->IsEditing());
		Key(EKeys::W);
		TestEqual(FString(C.Button) + TEXT(": the game gets keys again"), Game->Keys, Before + 2);
		P->GetField()->BeginEditing();
		Type(TEXT("ab"));
		Key(EKeys::Escape);
		TestFalse(FString(C.Button) + TEXT(": Escape ends typing"), P->GetField()->IsEditing());
		TestEqual(FString(C.Button) + TEXT(": Escape sends nothing"), C.Sent(), FString(C.Page == EPersonalUICommunityPage::Squelch ? TEXT("wasd (character)") : TEXT("wasd")));
		Host->SetContent(SNullWidget::NullWidget);
	}
	return true;
}

// The takeover: retail's social panel opens the new pages; with the new interface off, retail's panel as before; Send Tell and the
// game's chat input.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICommunityTakeoverTest, "ACE.Personal.UI.Community.Takeover",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICommunityTakeoverTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICommunityTests;
	FCommunityFixture F(TEXT("Takeover"));
	AddFriends(F.Snap);
	F.Push();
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
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); FPersonalNewInterface::SetChatEntryForTests(Binder, nullptr); Binder->Shutdown(); Canvas->SetGameplayBinder(nullptr); Manager->Shutdown(); Dat->Deinitialize(); };
	auto Visible = [&](const TCHAR* Name)
	{
		const TSharedPtr<FACEUIElement> Element = Manager->FindElementByName(Name);
		return Element.IsValid() && Element->bVisible;
	};
	const TCHAR* Panel = TEXT("RootGameplay_FloatyPanel_Field");
	const TCHAR* Social = TEXT("SocialPanel_Field");
	auto FrontShows = [&](EPersonalUICommunityPage Page)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		return !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == Section() && PersonalUIMenu::PageOf(Front) == int32(Page);
	};

	PersonalUIMenu::RegisterKeys();
	FPersonalNewInterface::SetActive(true);
	TestEqual(TEXT("nine retail pages taken over: the inventory, the skill panel, Character Information, the spell panel, the Quests panel, the book window, the social panel, (stage E5) the options panel, (map build 2) the World panel"),
		FPersonalNewInterface::NumTakeovers(), 9);
	struct FCase { const TCHAR* Tab; EPersonalUICommunityPage Page; };
	for (const FCase& C : {FCase{TEXT("AllegiancePage"), EPersonalUICommunityPage::Allegiance}, FCase{TEXT("FellowshipPage"), EPersonalUICommunityPage::Fellowship},
		FCase{TEXT("FriendsPage"), EPersonalUICommunityPage::Friends}, FCase{TEXT("SquelchPage"), EPersonalUICommunityPage::Squelch}})
	{
		// The keys (ToggleGameplayPanel with the tab).
		Binder->ToggleGameplayPanel(Social, C.Tab);
		TestFalse(FString::Printf(TEXT("'%s': the retail panel stays closed"), C.Tab), Visible(Panel) && Visible(Social));
		TestTrue(FString::Printf(TEXT("'%s': the new page shows"), C.Tab), FrontShows(C.Page));
		Binder->ToggleGameplayPanel(Social, C.Tab);
		TestTrue(FString::Printf(TEXT("'%s' again: it closes"), C.Tab), PersonalUIMenu::OpenWindows().Num() == 0);
	}
	// The toolbar's button (ShowPanelPage, no tab): the key page, Fellowship; a window on the section comes to the front and keeps its page.
	Binder->OpenGameplayPanel(Social);
	TestTrue(TEXT("the toolbar's button: Fellowship"), FrontShows(EPersonalUICommunityPage::Fellowship) && !(Visible(Panel) && Visible(Social)));
	PersonalUIMenu::OnPageTab(PersonalUIMenu::FrontWindow(), int32(EPersonalUICommunityPage::Squelch));
	Binder->OpenGameplayPanel(Social);
	TestTrue(TEXT("the toolbar's button with the section open: it stays on its page"), FrontShows(EPersonalUICommunityPage::Squelch) && PersonalUIMenu::OpenWindows().Num() == 1);
	PersonalUIMenu::CloseAll(TEXT("test"));
	// The Community key opens Fellowship.
	PersonalUIMenu::SectionKey(Section(), INDEX_NONE, TEXT("test"));
	TestTrue(TEXT("the Community key: Fellowship"), FrontShows(EPersonalUICommunityPage::Fellowship));
	PersonalUIMenu::CloseAll(TEXT("test"));

	// Send Tell with the game's chat input: the text in it, and it gets the keyboard.
	UACEChatEntry* Entry = NewObject<UACEChatEntry>(Binder);
	FPersonalNewInterface::SetChatEntryForTests(Binder, Entry);
	F.TellHook = [Binder](const FString& Text) { FPersonalNewInterface::StartTell(Binder, Text); };
	TSharedPtr<SWindow> ChatWindow;
	if (FSlateApplication::IsInitialized())
	{
		ChatWindow = SNew(SWindow).ClientSize(FVector2D(400.0, 100.0))[Entry->TakeWidget()];
		FSlateApplication::Get().AddWindow(ChatWindow.ToSharedRef(), false);
	}
	ON_SCOPE_EXIT { if (ChatWindow) { FSlateApplication::Get().RequestDestroyWindow(ChatWindow.ToSharedRef()); } };
	const FString Id = Open(EPersonalUICommunityPage::Friends);
	if (const TSharedPtr<SPersonalUICommunityPage> P = PageOf(Id))
	{
		P->ClickRow(0);
		Click(P->GetButton(TEXT("Send Tell")));
		TestEqual(TEXT("Send Tell: the game's chat input reads /tell Anna, "), FPersonalNewInterface::ChatInputForTests(Binder), FString(TEXT("/tell Anna, ")));
		if (ChatWindow)
		{
			const TSharedPtr<SWidget> Chat = Entry->GetCachedWidget();
			TestTrue(TEXT("Send Tell: the chat input has the keyboard"), Chat && (Chat->HasKeyboardFocus() || Chat->HasFocusedDescendants()));
		}
	}
	PersonalUIMenu::CloseAll(TEXT("test"));

	// With the new interface off: retail's panel as before.
	FPersonalNewInterface::SetActive(false);
	Binder->ToggleGameplayPanel(Social, TEXT("FriendsPage"));
	TestTrue(TEXT("new interface off: the retail social panel opens"), Visible(Panel) && Visible(Social));
	TestEqual(TEXT("new interface off: no main menu window"), PersonalUIMenu::OpenWindows().Num(), 0);
	Binder->ToggleGameplayPanel(Social, TEXT("FriendsPage"));
	TestFalse(TEXT("new interface off: and closes"), Visible(Panel) && Visible(Social));
	PersonalUIMenu::UnregisterKeys();
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pictures (-RenderOffscreen)

namespace PersonalUICommunityTests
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

	/** The columns with near-white ink (the vitals numbers over a red, yellow or blue bar). */
	FIntPoint WhiteColumns(const FPicture& P, const FIntRect& Area)
	{
		int32 MinX = MAX_int32, MaxX = MIN_int32;
		for (int32 Y = FMath::Max(0, Area.Min.Y); Y < FMath::Min(P.H, Area.Max.Y); ++Y)
		{
			for (int32 X = FMath::Max(0, Area.Min.X); X < FMath::Min(P.W, Area.Max.X); ++X)
			{
				const FColor C = P.At(X, Y);
				if (FMath::Min3(C.R, C.G, C.B) > 170)
				{
					MinX = FMath::Min(MinX, X);
					MaxX = FMath::Max(MaxX, X);
				}
			}
		}
		return FIntPoint(MinX, MaxX);
	}

	int32 OptionOf(const FString& Text)
	{
		if (Text == TEXT("Ignore Allegiance Requests")) return PersonalUICommunityOption::IgnoreAllegianceRequests;
		if (Text == TEXT("Ignore Fellowship Requests")) return PersonalUICommunityOption::IgnoreFellowshipRequests;
		if (Text == TEXT("Automatically Accept Fellowship Requests")) return PersonalUICommunityOption::AutoAcceptFellowshipRequests;
		if (Text == TEXT("Share Fellowship Experience and Luminance")) return PersonalUICommunityOption::ShareFellowshipXP;
		if (Text == TEXT("Share Fellowship Loot")) return PersonalUICommunityOption::ShareFellowshipLoot;
		if (Text == TEXT("Appear Offline")) return PersonalUICommunityOption::AppearOffline;
		return 0;
	}

	/** The page laid out as a reference (community_rects.json at 100%): its names, lists, options and the selected row. */
	void FromReference(const FString& Name, const TSharedPtr<FJsonObject>& Page, FPersonalUICommunitySnapshot& Out, int32& OutSelected)
	{
		Out = Base();
		OutSelected = INDEX_NONE;
		for (const TSharedPtr<FJsonObject>& C : Objects(Page, TEXT("checks")))
		{
			if (const int32 O = OptionOf(C->GetStringField(TEXT("text"))))
			{
				Out.Options.Add(O, C->GetBoolField(TEXT("checked")));
			}
		}
		const TArray<FRefText> Other = RefTexts(Page, TEXT("other_text"), TEXT("text"));
		const TArray<TSharedPtr<FJsonObject>> Stat = Objects(Page, TEXT("stat_rows"));
		auto Value = [](const TSharedPtr<FJsonObject>& Row) { return Row->GetArrayField(TEXT("values"))[0]->AsObject()->GetStringField(TEXT("text")); };
		if (Name == TEXT("Community_Allegiance"))
		{
			FPersonalUIAllegiance& A = Out.Allegiance;
			A.bAny = true;
			A.Name = Other.Num() ? Other[0].Text : FString();
			A.Title = TEXT("Squire");
			A.ShownRank = A.Rank = 3;
			A.MonarchGuid = MonarchGuid;
			A.PatronGuid = PatronGuid;
			A.bMonarchRow = A.bPatronRow = true;
			A.Monarch = Member(MonarchGuid, *Stat[0]->GetStringField(TEXT("label")));
			A.MonarchFollowers = FCString::Atoi(*Value(Stat[0]));
			A.Patron = Member(PatronGuid, *Stat[1]->GetStringField(TEXT("label")), *Value(Stat[1]));
			const TArray<TSharedPtr<FJsonObject>> Rows = Objects(Page, TEXT("list_rows"));
			const TArray<FRefText> Ends = RefTexts(Page, TEXT("row_ends"), TEXT("text"));
			for (int32 I = 0; I < Rows.Num(); ++I)
			{
				const FString End = Ends.IsValidIndex(I) ? Ends[I].Text : FString();
				A.Vassals.Add(Member(0x50000500 + I, *Rows[I]->GetStringField(TEXT("text")).LeftChop(End.Len()), TEXT(""), 0));
				if (Rows[I]->GetBoolField(TEXT("selected")))
				{
					OutSelected = I;
				}
			}
		}
		else if (Name == TEXT("Community_Fellowship"))
		{
			FPersonalUIFellowship& F = Out.Fellowship;
			F.bIn = true;
			F.Name = Other.Num() ? Other[0].Text : FString();
			F.LeaderGuid = PlayerGuid;
			F.bShareXP = true;
			const TArray<TSharedPtr<FJsonObject>> Meters = Objects(Page, TEXT("meters"));
			for (int32 I = 0; I < Stat.Num(); ++I)
			{
				FString Level, Share;
				Value(Stat[I]).Split(TEXT("/"), &Level, &Share);
				FPersonalUIFellow Each = Fellow(I == 0 ? PlayerGuid : 0x50000600 + I, *Stat[I]->GetStringField(TEXT("label")), FCString::Atoi(*Level), FCString::Atoi(*Share));
				for (int32 K = 0; K < 3 && Meters.IsValidIndex(I * 3 + K); ++K)
				{
					FString Cur, Max;
					Meters[I * 3 + K]->GetStringField(TEXT("label")).Split(TEXT("/"), &Cur, &Max);
					(K == 0 ? Each.Health : K == 1 ? Each.Stamina : Each.Mana) = FCString::Atoi(*Cur);
					(K == 0 ? Each.HealthMax : K == 1 ? Each.StaminaMax : Each.ManaMax) = FCString::Atoi(*Max);
				}
				F.Fellows.Add(Each);
			}
		}
		else if (Name == TEXT("Community_Friends") || Name == TEXT("Community_Squelch"))
		{
			const TArray<TSharedPtr<FJsonObject>> Rows = Objects(Page, TEXT("table_all_rows"));
			for (int32 I = 0; I < Rows.Num(); ++I)
			{
				const TArray<TSharedPtr<FJsonValue>>& Cells = Rows[I]->GetArrayField(TEXT("cells"));
				const FString A = Cells[0]->AsObject()->GetStringField(TEXT("text")), B = Cells[1]->AsObject()->GetStringField(TEXT("text"));
				if (Name == TEXT("Community_Friends"))
				{
					// In the reference's order (the client sorts as retail does).
					Out.Friends.Add({0x50000700 + I, A, B == TEXT("Online")});
				}
				else
				{
					Out.Squelches.Add({B == TEXT("Account") ? 0 : 0x50000800 + I, A, B == TEXT("Account")});
				}
				if (Rows[I]->GetBoolField(TEXT("selected")))
				{
					OutSelected = I;
				}
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICommunityPicturesTest, "ACE.Personal.UI.Community.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICommunityPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICommunityTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FCommunityFixture F(TEXT("Pictures"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIControls::SetListInPlaceForTests(true);
	const FString Out = PictureDir() / TEXT("Community");
	TSharedPtr<FJsonObject> Rects;
	{
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/community_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/community_rects.json) are not on this computer: pictures only."));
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
	TArray<FIntRect> ListRects;
	Summary.Add(TEXT("Picture | step | worst rect (px, piece) | pixels outside text, the fields' insides and the scrollbar: mean, share > 24 | sizes"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	struct FShot
	{
		const TCHAR* Name;
		EPersonalUICommunityPage Page;
		/** Buttons the card draws available where the decisions draw them not available (left out of the pixels). */
		TArray<FString> StateDiffers;
	};
	const FShot Shots[] = {
		{TEXT("Community_Allegiance"), EPersonalUICommunityPage::Allegiance, {}},
		{TEXT("Community_FellowshipNew"), EPersonalUICommunityPage::Fellowship, {TEXT("Create Fellowship")}},
		{TEXT("Community_Fellowship"), EPersonalUICommunityPage::Fellowship, {TEXT("Leader"), TEXT("Dismiss")}},
		{TEXT("Community_Friends"), EPersonalUICommunityPage::Friends, {}},
		{TEXT("Community_Squelch"), EPersonalUICommunityPage::Squelch, {}},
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
			PersonalUICommunity::Tick(0.f);
			int32 Selected = INDEX_NONE;
			FromReference(Shot.Name, *Page100, F.Snap, Selected);
			F.Push();
			for (int32 N = 1; N <= 4; ++N)
			{
				PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
			}
			const FString Id = PersonalUIMenu::OpenNew(Section(), int32(Shot.Page), FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
			PersonalUICommunity::Tick(0.f);
			Render(Root, Screen);
			TSharedPtr<SPersonalUICommunityPage> P = PageOf(Id);
			if (!TestTrue(At + TEXT(": the page ") + Shot.Name, P.IsValid()))
			{
				continue;
			}
			if (Selected != INDEX_NONE)
			{
				P->ClickRow(Selected);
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

			// The pieces' places (within 2 px; the thirds, the fellows' bars and the six buttons, within 1 px).
			double Worst = 0.0;
			FString WorstPiece;
			auto Note = [&](const FString& Text, double Largest, double Within)
			{
				TestTrue(Text, Largest <= Within);
			};
			auto Check = [&](const FString& Piece, const FIntRect& C, const FRefRect& R, double Within = 2.0)
			{
				const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - R.X), FMath::Abs(C.Min.Y - R.Y)), FMath::Max(FMath::Abs(C.Width() - R.W), FMath::Abs(C.Height() - R.H)));
				if (Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Piece;
				}
				Note(FString::Printf(TEXT("%s: %s %s within %.0f px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, Shot.Name, *Piece, Within, C.Min.X, C.Min.Y, C.Width(), C.Height(),
					R.X, R.Y, R.W, R.H), Largest, Within);
			};
			auto CheckAt = [&](const FString& Piece, FVector2D C, FVector2D R, double Within = 2.0)
			{
				const double Largest = FMath::Max(FMath::Abs(C.X - R.X), FMath::Abs(C.Y - R.Y));
				if (Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Piece;
				}
				Note(FString::Printf(TEXT("%s: %s %s within %.0f px (client %.1f,%.1f, reference %.2f,%.2f)"), *At, Shot.Name, *Piece, Within, C.X, C.Y, R.X, R.Y), Largest, Within);
			};
			const TSharedPtr<FJsonObject>& Ref = *PageRef;
			const bool bThirds = Shot.Page == EPersonalUICommunityPage::Fellowship && P->IsInFellowshipForm();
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
			if (Shot.Page == EPersonalUICommunityPage::Allegiance || (Shot.Page == EPersonalUICommunityPage::Fellowship && P->IsInFellowshipForm()))
			{
				// The left column 330 css px on both; Vassals and Fellows the same rectangle: at 370,44 to the content area's right,
				// down to the bottom line.
				const FIntRect Box = Of(P->GetScrollBox());
				Rule(TEXT("the left column's width (the rule)"), Of(P->GetRule()).Width(), Css(346.f, Step) - Css(16.f, Step));
				Rule(TEXT("the list's left"), Box.Min.X - PageAt.X, Css(370.f, Step));
				Rule(TEXT("the list's top"), Box.Min.Y - PageAt.Y, Css(44.f, Step));
				Rule(TEXT("the list's width"), Box.Width(), Css(PageArea.Right(), Step) - Css(370.f, Step));
				OnLine(Shot.Page == EPersonalUICommunityPage::Allegiance ? TEXT("Vassals") : TEXT("Fellows"), Box);
				ListRects.Add(FIntRect(Box.Min - PageAt, Box.Max - PageAt));
			}
			if (Shot.Page == EPersonalUICommunityPage::Friends || Shot.Page == EPersonalUICommunityPage::Squelch)
			{
				// Status and Type: 165 css px at the list's right edge on both pages (their text 8 css px in at each side).
				const FIntRect Head = Of(P->GetTableHead()), Second = Of(P->GetHeadBoxes()[1]);
				Rule(TEXT("the second column's left"), Second.Min.X - Head.Max.X, Css(8.f, Step) - Css(165.f, Step));
				Rule(TEXT("the second column's text width"), Second.Width(), Css(149.f, Step));
				// The table to 24 left of the right column (300 at the content area's right), down to the bottom line.
				const FIntRect Box = Of(P->GetScrollBox());
				Rule(TEXT("the table's width"), Box.Width(), Css(PageArea.Right() - 324.f, Step) - Css(16.f, Step));
				OnLine(TEXT("the table"), Box);
				// The head row's one look (2026-11-28): the 1 css px thin-line over the table's full width, no 2 px rule, the
				// table's ground behind it (the table has rows here).
				const PersonalUIPageRuleCheck::FHeadLook Look = PersonalUIPageRuleCheck::Measure(Client, Head, PersonalUISizes::Px(PersonalUISizes::ESize::Outline, Step));
				TestEqual(At + TEXT(": ") + Shot.Name + TEXT(": the head's line is thin-line over the table's full width"), Look.LineMisses, 0);
				TestTrue(At + TEXT(": ") + Shot.Name + TEXT(": the head's line is 1 css px (no 2 px rule)"), Look.bOneLine);
				TestTrue(At + TEXT(": ") + Shot.Name + FString::Printf(TEXT(": the head on the table's ground (%02x%02x%02x)"), Look.Ground.R, Look.Ground.G, Look.Ground.B),
					PersonalUIPageRuleCheck::Near(Look.Ground, PersonalUIPageRuleCheck::TableGround(), 3));
				Heads.Add(FString::Printf(TEXT("%s | %d | line %d of %d thin-line | one line %s | ground %02x%02x%02x"), Shot.Name, Step, Look.LineSamples - Look.LineMisses,
					Look.LineSamples, Look.bOneLine ? TEXT("yes") : TEXT("no"), Look.Ground.R, Look.Ground.G, Look.Ground.B));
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
			// 2026-11-27: with no bar a list runs the box's whole inside (the card draws a bar to show its place): a piece that
			// ends at the reference's bar ends at the box's edge, and one in the right half moves with it. The fellows' three bars
			// share the wider row (ToBarThird).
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
			auto ToBarThird = [&](FRefRect R, int32 K)
			{
				if (bNoBar)
				{
					const FRefRect& Box = Boxes[0];
					const double In = 10.0 * Step / 100.0, Gap = 6.0 * Step / 100.0;
					const double W = (Box.W - 2.0 * In - 2.0 * Gap) / 3.0;
					R.X = Box.X + In + K * (W + Gap);
					R.W = W;
				}
				return R;
			};
			for (const FRefText& H : RefTexts(Ref, TEXT("headings"), TEXT("text")))
			{
				if (H.Text.StartsWith(TEXT("Fellows")))
				{
					// Fellows with Level / XP Share at the heading's end: the heading's place and the end text's right end.
					const int32 I = P->GetHeadingTexts().IndexOfByKey(TEXT("Fellows"));
					if (TestTrue(At + TEXT(": the heading Fellows"), P->GetHeadings().IsValidIndex(I) && P->GetHeadingEnd().IsValid()))
					{
						const FIntRect C = Of(P->GetHeadings()[I]);
						CheckAt(TEXT("heading Fellows"), FVector2D(C.Min.X, C.Min.Y), FVector2D(H.Rect.X, H.Rect.Y));
						CheckAt(TEXT("heading's end text, right end"), FVector2D(Of(P->GetHeadingEnd()).Max.X, 0.0), FVector2D(H.Rect.X + H.Rect.W, 0.0));
					}
					continue;
				}
				const int32 I = P->GetHeadingTexts().IndexOfByKey(H.Text);
				if (TestTrue(At + TEXT(": the heading ") + H.Text, P->GetHeadings().IsValidIndex(I)))
				{
					Check(TEXT("heading ") + H.Text, Of(P->GetHeadings()[I]), H.Rect);
				}
			}
			const TArray<TSharedPtr<FJsonObject>> StatRows = Objects(Ref, TEXT("stat_rows"));
			for (int32 I = 0; I < StatRows.Num(); ++I)
			{
				const FString Label = StatRows[I]->GetStringField(TEXT("label"));
				const FRefRect V = RectField(StatRows[I]->GetArrayField(TEXT("values"))[0]->AsObject(), TEXT("rect"));
				FIntRect Row;
				TSharedPtr<SWidget> Value;
				if (Shot.Page == EPersonalUICommunityPage::Allegiance)
				{
					const TSharedPtr<SPersonalUICharacterRow> R = I == 0 ? P->GetMonarchRow() : P->GetPatronRow();
					if (R)
					{
						Row = Of(R);
						Value = R->GetValueBox();
					}
				}
				else if (P->GetRowCells(I).Num() == 2)
				{
					Row = FIntRect(Of(P->GetRowCells(I)[0]).Min, Of(P->GetRowCells(I)[1]).Max);
					Value = P->GetRowCells(I)[1];
				}
				if (TestTrue(At + TEXT(": the row ") + Label, Value.IsValid()))
				{
					const bool bInList = Shot.Page != EPersonalUICommunityPage::Allegiance;
					Check(TEXT("row ") + Label, Row, bInList ? ToBar(RectField(StatRows[I], TEXT("rect"))) : RectField(StatRows[I], TEXT("rect")));
					const FRefRect VAt = bInList ? ToBar(V) : V;
					CheckAt(TEXT("value ") + Label + TEXT("'s right end"), FVector2D(Of(Value).Max.X, 0.0), FVector2D(VAt.X + VAt.W, 0.0));
				}
			}
			const TArray<TSharedPtr<FJsonObject>> Meters = Objects(Ref, TEXT("meters"));
			for (int32 I = 0; I < Meters.Num(); ++I)
			{
				const TArray<TSharedPtr<SPersonalUIVitalBar>> Row = P->GetBars(I / 3);
				if (TestTrue(FString::Printf(TEXT("%s: fellow %d's bar %d"), *At, I / 3 + 1, I % 3 + 1), Row.IsValidIndex(I % 3)))
				{
					Check(FString::Printf(TEXT("fellow %d's %s bar"), I / 3 + 1, *Meters[I]->GetStringField(TEXT("kind"))), Of(Row[I % 3]), ToBarThird(RectField(Meters[I], TEXT("rect")), I % 3), 1.0);
					TestEqual(At + TEXT(": the bar's numbers"), Row[I % 3]->GetText(), Meters[I]->GetStringField(TEXT("label")));
				}
			}
			const TArray<FRefRect> Blocks = RefRects(Ref, TEXT("fellow_blocks"));
			for (int32 I = 0; I < Blocks.Num(); ++I)
			{
				if (TestTrue(FString::Printf(TEXT("%s: fellow block %d"), *At, I + 1), P->GetRow(I).IsValid()))
				{
					Check(FString::Printf(TEXT("fellow block %d"), I + 1), Of(P->GetRow(I)), ToBar(Blocks[I]));
				}
			}
			const TArray<FRefText> Ends = RefTexts(Ref, TEXT("row_ends"), TEXT("text"));
			for (int32 I = 0; I < Ends.Num(); ++I)
			{
				if (P->GetRowCells(I).Num() == 2 && P->GetRowCells(I)[1])
				{
					CheckAt(FString::Printf(TEXT("row %d's end text, right end"), I + 1), FVector2D(Of(P->GetRowCells(I)[1]).Max.X, 0.0), FVector2D(ToBar(Ends[I].Rect).X + ToBar(Ends[I].Rect).W, 0.0));
				}
			}
			const TArray<FRefRect> Rules = RefRects(Ref, TEXT("rules"));
			if (Rules.Num() && TestTrue(At + TEXT(": the rule"), P->GetRule().IsValid()))
			{
				Check(TEXT("rule"), Of(P->GetRule()), Rules[0]);
			}
			const TArray<TSharedPtr<FJsonObject>> ListRows = Objects(Ref, TEXT("list_rows"));
			for (int32 I = 0; I < ListRows.Num(); ++I)
			{
				if (TestTrue(FString::Printf(TEXT("%s: list row %d"), *At, I + 1), P->GetRow(I).IsValid()))
				{
					Check(FString::Printf(TEXT("list row %d"), I + 1), Of(P->GetRow(I)), ToBar(RectField(ListRows[I], TEXT("rect"))));
				}
			}
			for (const FRefText& T : RefTexts(Ref, TEXT("buttons"), TEXT("text")))
			{
				const TSharedPtr<SPersonalUIButton> B = P->GetButton(T.Text);
				if (TestTrue(At + TEXT(": the button ") + T.Text, B.IsValid()))
				{
					Check(TEXT("button ") + T.Text, Of(B), T.Rect, bThirds ? 1.0 : 2.0);
				}
			}
			for (const TSharedPtr<FJsonObject>& C : Objects(Ref, TEXT("checks")))
			{
				const FString Text = C->GetStringField(TEXT("text"));
				const TSharedPtr<SPersonalUICheck> W = P->GetCheck(OptionOf(Text));
				if (TestTrue(At + TEXT(": the check box ") + Text, W.IsValid()))
				{
					const FIntRect R = Of(W);
					Check(TEXT("check ") + Text, R, RectField(C, TEXT("rect")));
					const int32 Box = PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step);
					const FRefRect RB = RectField(C, TEXT("box"));
					CheckAt(TEXT("check box of ") + Text, FVector2D(R.Min.X, R.Min.Y + (R.Height() - Box) / 2.0), FVector2D(RB.X, RB.Y));
				}
			}
			for (const FRefText& T : RefTexts(Ref, TEXT("inputs"), TEXT("label")))
			{
				if (TestTrue(At + TEXT(": the field ") + T.Text, P->GetField().IsValid()))
				{
					Check(TEXT("field ") + T.Text, Of(P->GetField()), T.Rect);
				}
			}
			for (const FRefText& T : RefTexts(Ref, TEXT("labels"), TEXT("text")))
			{
				const int32 I = P->GetLabelTexts().IndexOfByKey(T.Text);
				if (TestTrue(At + TEXT(": the label ") + T.Text, P->GetLabels().IsValidIndex(I)))
				{
					Check(TEXT("label ") + T.Text, Of(P->GetLabels()[I]), T.Rect);
				}
			}
			const TArray<FRefText> Head = RefTexts(Ref, TEXT("table_head"), TEXT("text"));
			if (Head.Num() && TestTrue(At + TEXT(": the table's head"), P->GetTableHead().IsValid()))
			{
				const FRefText& Last = Head.Last();
				Check(TEXT("the table's head"), Of(P->GetTableHead()), ToBar(FRefRect{Head[0].Rect.X, Head[0].Rect.Y, Last.Rect.X + Last.Rect.W - Head[0].Rect.X, Head[0].Rect.H}));
				for (int32 I = 0; I < Head.Num() && I < P->GetHeadBoxes().Num(); ++I)
				{
					CheckAt(TEXT("head ") + Head[I].Text + TEXT("'s left"), FVector2D(Of(P->GetHeadBoxes()[I]).Min.X, 0.0), FVector2D(ToBar(Head[I].Rect).X + Css(8.f, Step), 0.0));
				}
			}
			const TArray<TSharedPtr<FJsonObject>> TableRows = Objects(Ref, TEXT("table_all_rows"));
			for (int32 I = 0; I < TableRows.Num(); ++I)
			{
				if (TestTrue(FString::Printf(TEXT("%s: table row %d"), *At, I + 1), P->GetRow(I).IsValid()))
				{
					Check(FString::Printf(TEXT("table row %d"), I + 1), Of(P->GetRow(I)), ToBar(RectField(TableRows[I], TEXT("rect"))));
				}
			}
			// The texts (the name blocks, the not-in-one texts): their ink where the reference's is.
			// Their widths are the font engines' (Slate's advances differ from the browser's by 1 to 2 percent): a left-aligned text's left
			// and top, a centered one's middle and top.
			const bool bCentered = Shot.Page != EPersonalUICommunityPage::Fellowship || P->IsInFellowshipForm();
			TArray<FRefText> Texts = RefTexts(Ref, TEXT("other_text"), TEXT("text"));
			for (const FRefText& T : Texts)
			{
				const FIntRect Area(FMath::FloorToInt(T.Rect.X) - Css(8.f, Step), FMath::FloorToInt(T.Rect.Y) - 2, FMath::CeilToInt(T.Rect.X + T.Rect.W) + Css(8.f, Step),
					FMath::CeilToInt(T.Rect.Y + T.Rect.H) + 2);
				const FIntPoint A = InkColumns(Client, Area), B = InkColumns(Reference, Area);
				const FString Short = T.Text.Left(24);
				CheckAt(TEXT("text '") + Short + TEXT("' top"), FVector2D(0.0, FirstInkRow(Client, Area)), FVector2D(0.0, FirstInkRow(Reference, Area)));
				if (bCentered)
				{
					CheckAt(TEXT("text '") + Short + TEXT("' middle"), FVector2D((A.X + A.Y) / 2.0, 0.0), FVector2D((B.X + B.Y) / 2.0, 0.0));
				}
				else
				{
					CheckAt(TEXT("text '") + Short + TEXT("' left"), FVector2D(A.X, 0.0), FVector2D(B.X, 0.0));
				}
			}

			// Pixels: text, the fields' insides and the scrollbar left out (examples, or drawn by another font engine).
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
			for (int32 I = 0; I < P->GetHeadings().Num(); ++I)
			{
				const FIntRect H = Of(P->GetHeadings()[I]);
				Skip.Add(FIntRect(H.Min - FIntPoint(2, 3), FIntPoint(H.Min.X + Css(24.f, Step) + PersonalUIFonts::WidthPx(P->GetHeadingTexts()[I], PersonalUIFonts::Section(), Step) + 6, H.Max.Y + 3)));
			}
			for (const FRefText& H : RefTexts(Ref, TEXT("headings"), TEXT("text")))
			{
				const FString Word = H.Text.StartsWith(TEXT("Fellows")) ? FString(TEXT("Fellows")) : H.Text;
				Skip.Add(FIntRect(FMath::FloorToInt(H.Rect.X) - 2, FMath::FloorToInt(H.Rect.Y) - 3,
					FMath::CeilToInt(H.Rect.X) + Css(24.f, Step) + PersonalUIFonts::WidthPx(Word, PersonalUIFonts::Section(), Step) + 6, FMath::CeilToInt(H.Rect.Y + H.Rect.H) + 3));
			}
			SkipWidget(P->GetHeadingEnd(), 3);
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
			for (int32 I = 0; I < P->GetRowIds().Num(); ++I)
			{
				for (const TSharedPtr<SWidget>& W : P->GetRowCells(I))
				{
					SkipWidget(W, 3);
				}
				for (const TSharedPtr<SPersonalUIVitalBar>& Bar : P->GetBars(I))
				{
					SkipWidget(Bar->GetTextBox(), 1);
				}
			}
			for (const TSharedPtr<FJsonObject>& Row : ListRows)
			{
				const FRefRect R = RectField(Row, TEXT("rect"));
				SkipRef(FRefRect{R.X + Css(6.f, Step), R.Y + Css(6.f, Step), double(Css(150.f, Step)), R.H - Css(12.f, Step)}, 1);
			}
			for (const FRefText& T : Ends)
			{
				SkipRef(T.Rect, 3);
			}
			for (const TSharedPtr<FJsonObject>& Meter : Meters)
			{
				SkipRef(RectField(Meter, TEXT("label_rect")), 1);
			}
			for (const TSharedPtr<SPersonalUICharacterRow>& Row : {P->GetMonarchRow(), P->GetPatronRow()})
			{
				if (Row)
				{
					SkipWidget(Row->GetLabelBox(), 3);
					SkipWidget(Row->GetValueBox(), 3);
				}
			}
			for (const TSharedPtr<FJsonObject>& Row : StatRows)
			{
				const FRefRect R = RectField(Row, TEXT("rect"));
				SkipRef(FRefRect{R.X, R.Y + 1, double(Css(160.f, Step)), R.H - 2}, 1);
				SkipRef(RectField(Row->GetArrayField(TEXT("values"))[0]->AsObject(), TEXT("rect")), 3);
			}
			for (const FRefText& T : Texts)
			{
				SkipRef(T.Rect, 4);
			}
			for (const FRefText& T : RefTexts(Ref, TEXT("paragraph_text"), TEXT("text")))
			{
				SkipRef(T.Rect, 4);
			}
			for (const TSharedPtr<SWidget>& W : P->GetTexts())
			{
				SkipWidget(W, 4);
			}
			for (const int32 O : P->GetCheckOptions())
			{
				for (const TSharedPtr<STextBlock>& L : P->GetCheck(O)->GetLabelLines())
				{
					SkipWidget(L, 3);
				}
			}
			for (const TSharedPtr<FJsonObject>& C : Objects(Ref, TEXT("checks")))
			{
				const FRefRect R = RectField(C, TEXT("rect")), B = RectField(C, TEXT("box"));
				SkipRef(FRefRect{B.X + B.W + 2, R.Y, R.W - B.W - 2, R.H}, 2);
			}
			// The buttons' labels, the field's inside.
			for (const FString& Word : P->GetButtonWords())
			{
				SkipInside(P->GetButton(Word), 4.f);
			}
			for (const FRefText& T : RefTexts(Ref, TEXT("buttons"), TEXT("text")))
			{
				SkipRefInside(T.Rect, 4.f);
				if (Shot.StateDiffers.Contains(T.Text))
				{
					// The card draws it available; the decision draws it not available here.
					SkipRef(T.Rect, 2);
				}
			}
			SkipInside(P->GetField(), 4.f);
			for (const FRefText& T : RefTexts(Ref, TEXT("inputs"), TEXT("label")))
			{
				SkipRefInside(T.Rect, 4.f);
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

		// Text centering (the theme's rule: single-line text on its capitals, within 0.6 px; centered blocks within 1 px across): the
		// name blocks, the buttons, the table heads and rows, the list rows, the fellows' lines and their vitals numbers, the check
		// labels (one line and two), the labels over the fields.
		{
			ON_SCOPE_EXIT { SPersonalUICommunityPage::SetLabelsForTests(FString()); };
			for (const int32 Pass : {0, 1})
			{
				// Pass 1: a label long enough to take two lines.
				SPersonalUICommunityPage::SetLabelsForTests(Pass == 0 ? TEXT("HHHH") : TEXT("HHHH HHHH HHHH HHHH HHHH HHHH HHHH HHHH"));
				for (const EPersonalUICommunityPage Which : {EPersonalUICommunityPage::Allegiance, EPersonalUICommunityPage::Fellowship, EPersonalUICommunityPage::Friends,
					EPersonalUICommunityPage::Squelch})
				{
					for (const bool bIn : {false, true})
					{
						if ((bIn && Which != EPersonalUICommunityPage::Fellowship) || (Pass == 1 && (Which != EPersonalUICommunityPage::Fellowship || bIn)))
						{
							continue;
						}
						PersonalUIMenu::CloseAll(TEXT("test"));
						PersonalUICommunity::Tick(0.f);
						F.Snap = Base();
						F.Snap.Allegiance.bAny = true;
						F.Snap.Allegiance.Name = TEXT("HHHH");
						F.Snap.Allegiance.MonarchGuid = MonarchGuid;
						// No patron and a player selected: Swear available (a label drawn not available is dimmed).
						F.Snap.Allegiance.PatronGuid = 0;
						F.Snap.Target = {OtherPlayer, TEXT("HHHH"), true};
						F.Snap.Allegiance.bMonarchRow = F.Snap.Allegiance.bPatronRow = true;
						F.Snap.Allegiance.Monarch = Member(MonarchGuid, TEXT("HHHH"));
						F.Snap.Allegiance.Patron = Member(PatronGuid, TEXT("HHHH"), TEXT("HHHH"));
						F.Snap.Allegiance.Vassals = {Member(VassalOne, TEXT("HHHH")), Member(VassalTwo, TEXT("HHHH"))};
						if (bIn)
						{
							AddFellowship(F.Snap);
							F.Snap.Fellowship.Name = TEXT("HHHH");
							for (FPersonalUIFellow& Fl : F.Snap.Fellowship.Fellows)
							{
								Fl.Name = TEXT("HHHH");
								Fl.Health = Fl.HealthMax = Fl.Stamina = Fl.StaminaMax = Fl.Mana = Fl.ManaMax = 111;
							}
						}
						F.Snap.Friends = {{Anna, TEXT("HHHH"), true}, {Zed, TEXT("HHHH"), true}};
						F.Snap.Squelches = {{CharSquelch, TEXT("HHHH"), false}, {0, TEXT("HHHI"), true}};
						F.Push();
						const FString Id = PersonalUIMenu::OpenNew(Section(), int32(Which), FString(), TEXT("test"));
						D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
						PersonalUICommunity::Tick(0.f);
						Render(Root, Screen);
						const TSharedPtr<SPersonalUICommunityPage> P = PageOf(Id);
						if (!P)
						{
							continue;
						}
						if (Which == EPersonalUICommunityPage::Friends || (Which == EPersonalUICommunityPage::Fellowship && bIn))
						{
							P->ClickRow(1);
						}
						if (P->GetField().IsValid())
						{
							// The buttons that wait for this entry are available, their labels not dimmed.
							P->GetField()->SetText(FText::FromString(TEXT("HHHH")));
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
						auto Across = [&](const FString& Name, const FIntRect& Area, double Middle)
						{
							const FIntPoint Ink = InkColumns(Pic, Area);
							const double Off = (Ink.X + Ink.Y + 1) / 2.0 - Middle;
							TestTrue(FString::Printf(TEXT("%s: %s centered across (off %+.2f px)"), *At, *Name, Off), Ink.X <= Ink.Y && FMath::Abs(Off) <= 1.0);
							Centering.Add(FString::Printf(TEXT("%s | %d | across off %+.2f px"), *Name, Step, Off));
						};
						auto Button = [&](const TCHAR* Name, const TSharedPtr<SPersonalUIButton>& B, bool bLow)
						{
							if (!TestTrue(At + TEXT(": the button ") + Name, B.IsValid()))
							{
								return;
							}
							const FIntRect R = RectOf(B);
							const PersonalUIFrame::FSpan Inside = SPersonalUIButton::InsidePx(EPersonalUIButtonColor::Red, bLow, Step);
							Measure(Name, FIntRect(R.Min.X + Css(4.f, Step), R.Min.Y + 1, R.Max.X - Css(4.f, Step), R.Max.Y - 1), R.Min.Y + (Inside.Top + Inside.Bottom) / 2.0);
							Across(Name, FIntRect(R.Min.X + Css(4.f, Step), R.Min.Y + Css(4.f, Step), R.Max.X - Css(4.f, Step), R.Max.Y - Css(4.f, Step)), (R.Min.X + R.Max.X) / 2.0);
						};
						auto Block = [&](const FString& Name, const TSharedPtr<SWidget>& Box, bool bCaps)
						{
							// A name block's line: across the column, and on its capitals in its line box.
							const FIntRect R = RectOf(Box);
							Across(Name, FIntRect(R.Min.X, R.Min.Y + 1, R.Max.X, R.Max.Y - 1), (R.Min.X + R.Max.X) / 2.0);
							if (bCaps)
							{
								Measure(Name, FIntRect(R.Min.X, R.Min.Y - 1, R.Max.X, R.Max.Y + 1), R.Min.Y + R.Height() / 2.0);
							}
						};
						auto CheckLines = [&](const FString& Name, int32 Option)
						{
							const TSharedPtr<SPersonalUICheck> C = P->GetCheck(Option);
							if (!TestTrue(At + TEXT(": ") + Name, C.IsValid()))
							{
								return;
							}
							const FIntRect R = RectOf(C);
							const int32 Line = PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Body, Step);
							const int32 Lines = C->GetLabelLines().Num();
							if (Pass == 1)
							{
								TestTrue(At + TEXT(": ") + Name + TEXT(" takes two lines"), Lines >= 2);
							}
							for (int32 I = 0; I < Lines; ++I)
							{
								const FIntRect L = RectOf(C->GetLabelLines()[I]);
								Measure(FString::Printf(TEXT("%s, line %d of %d"), *Name, I + 1, Lines), FIntRect(L.Min.X - 2, R.Min.Y + Line * I, L.Max.X + 2, R.Min.Y + Line * (I + 1)),
									R.Min.Y + Line * I + Line / 2.0);
							}
						};
						auto LabelAt = [&](int32 I)
						{
							const FIntRect L = RectOf(P->GetLabels()[I]);
							const FIntRect Box(L.Min, L.Min + FIntPoint(Css(100.f, Step), Css(float(PersonalUISizes::TextLineCss), Step)));
							Measure(TEXT("Label over a field"), FIntRect(Box.Min.X - 2, Box.Min.Y - 1, Box.Max.X, Box.Max.Y + 1), Box.Min.Y + Box.Height() / 2.0);
						};
						if (Pass == 1)
						{
							// The page's check boxes keep their places for retail's labels; a long label in each would run into the next, so the
							// two-line label is measured on a check box alone, as the page makes it (306 css px wide).
							const TSharedRef<SPersonalUICheck> Alone = SNew(SPersonalUICheck).Text(FText::FromString(TEXT("HHHH HHHH HHHH HHHH HHHH HHHH HHHH HHHH"))).WrapWidthCss(306);
							const int32 Line = PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Body, Step);
							const int32 Lines = Alone->GetLabelLines().Num();
							const FIntPoint Size(Css(400.f, Step), Css(120.f, Step));
							const int32 Top = Css(20.f, Step), Left = Css(20.f, Step);
							const TSharedRef<SPersonalUIPxCanvas> Holder = SNew(SPersonalUIPxCanvas);
							Holder->SetSizePx(Size);
							Holder->Add(Alone, FIntRect(Left, Top, Left + Css(306.f, Step), Top + Line * Lines));
							const TSharedRef<SWidget> AloneRoot = SNew(SOverlay)
								+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
								+ SOverlay::Slot()[SNew(SPersonalUIScaler)[Holder]];
							Render(AloneRoot, Size);
							const FPicture Two = Render(AloneRoot, Size);
							TestTrue(At + TEXT(": the long label takes two lines"), Lines == 2);
							for (int32 I = 0; I < Lines; ++I)
							{
								const FIntRect L = RectOf(Alone->GetLabelLines()[I]);
								const FCaps C = MeasureCaps(Two, FIntRect(L.Min.X - 2, Top + Line * I, L.Max.X + 2, Top + Line * (I + 1)));
								const double Off = C.Middle() - (Top + Line * I + Line / 2.0);
								TestTrue(FString::Printf(TEXT("%s: check box label of two lines, line %d on its capitals (off %+.2f px)"), *At, I + 1, Off), C.bFound && FMath::Abs(Off) <= 0.6);
								Centering.Add(FString::Printf(TEXT("Check box label of two lines, line %d | %d | capitals off %+.2f px"), I + 1, Step, Off));
							}
							// The box on the lines' middle (the box's column, its rows that differ from the ground above it).
							int32 BoxTop = INDEX_NONE, BoxBottom = INDEX_NONE;
							const int32 BoxX = Left + Css(10.f, Step);
							for (int32 Y = Top; Y < Top + Line * Lines; ++Y)
							{
								if (FMath::Abs(Two.Luma(BoxX, Y) - Two.Luma(BoxX, Top - 4)) > 12.f)
								{
									BoxTop = BoxTop == INDEX_NONE ? Y : BoxTop;
									BoxBottom = Y + 1;
								}
							}
							const double BoxOff = (BoxTop + BoxBottom) / 2.0 - (Top + Line * Lines / 2.0);
							TestTrue(FString::Printf(TEXT("%s: the check box on the two lines' middle (off %+.2f px)"), *At, BoxOff), BoxTop != INDEX_NONE && FMath::Abs(BoxOff) <= 1.0);
							Centering.Add(FString::Printf(TEXT("Check box on a two-line label | %d | off %+.2f px"), Step, BoxOff));
							continue;
						}
						if (Which == EPersonalUICommunityPage::Allegiance)
						{
							Block(TEXT("Name block: the name"), P->GetTexts()[0], true);
							Block(TEXT("Name block: the rank line"), P->GetTexts()[1], false);
							Button(TEXT("Button (Swear)"), P->GetButton(TEXT("Swear")), false);
							CheckLines(TEXT("Check box label (Ignore Allegiance Requests)"), PersonalUICommunityOption::IgnoreAllegianceRequests);
							const FIntRect Row = RectOf(P->GetRow(1)), T = RectOf(P->GetRowCells(1)[0]);
							const PersonalUIFrame::FSpan Inside = SPersonalUIListRow::InsidePx(Step);
							Measure(TEXT("List row (a vassal)"), FIntRect(T.Min.X - 2, Row.Min.Y + 1, T.Min.X + Css(80.f, Step), Row.Max.Y - 1), Row.Min.Y + (Inside.Top + Inside.Bottom) / 2.0);
						}
						else if (Which == EPersonalUICommunityPage::Fellowship && !bIn)
						{
							LabelAt(0);
							Button(TEXT("Button across the column (Create Fellowship)"), P->GetButton(TEXT("Create Fellowship")), false);
							CheckLines(TEXT("Check box label (Share Fellowship Loot)"), PersonalUICommunityOption::ShareFellowshipLoot);
						}
						else if (Which == EPersonalUICommunityPage::Fellowship)
						{
							Block(TEXT("Name block: the fellowship's name"), P->GetTexts()[0], true);
							Block(TEXT("Name block: the member count"), P->GetTexts()[1], false);
							Button(TEXT("Button, a third (Leader)"), P->GetButton(TEXT("Leader")), false);
							Button(TEXT("Button, a third (Disband)"), P->GetButton(TEXT("Disband")), false);
							const TArray<TSharedPtr<SWidget>> Cells = P->GetRowCells(1);
							if (Cells.Num() == 2)
							{
								const FIntRect N = RectOf(Cells[0]);
								Measure(TEXT("Fellow's line (the name)"), FIntRect(N.Min.X - 2, N.Min.Y, N.Min.X + Css(80.f, Step), N.Max.Y), N.Min.Y + N.Height() / 2.0);
							}
							for (const TSharedPtr<SPersonalUIVitalBar>& Bar : P->GetBars(1))
							{
								// The numbers on the bar's inside (inside its 2 css px border), centered both ways.
								const FIntRect R = RectOf(Bar);
								const int32 Border = Css(2.f, Step);
								const FIntRect In(R.Min.X + Border, R.Min.Y + Border, R.Max.X - Border, R.Max.Y - Border);
								// The numbers' ink inside their text's box (the bar's glint at its left end is white too), against the bar's middle.
								const FIntRect Box = RectOf(TextBlockOf(Bar->GetTextBox()));
								const FIntPoint Ink = WhiteColumns(Pic, FIntRect(FMath::Max(In.Min.X, Box.Min.X - 2), In.Min.Y, FMath::Min(In.Max.X, Box.Max.X + 2), In.Max.Y));
								const double Off = (Ink.X + Ink.Y + 1) / 2.0 - (In.Min.X + In.Max.X) / 2.0;
								TestTrue(FString::Printf(TEXT("%s: vitals numbers centered across (off %+.2f px)"), *At, Off), Ink.X <= Ink.Y && FMath::Abs(Off) <= 1.0);
								Centering.Add(FString::Printf(TEXT("Vitals numbers (%s) | %d | across off %+.2f px"), *Bar->GetText(), Step, Off));
								// Interface Scale fixes: the figures on their own: the bar's colored pixels black, the figures' greys kept. At 90% a figure's stem
								// falls on two pixels, each grey, no lighter than the gold bar's brightest rows, and was not told from them.
								FPicture Figures = Pic;
								for (int32 Y = FMath::Max(0, In.Min.Y); Y < FMath::Min(Pic.H, In.Max.Y); ++Y)
								{
									for (int32 X = FMath::Max(0, In.Min.X); X < FMath::Min(Pic.W, In.Max.X); ++X)
									{
										FColor& C = Figures.Pixels[Y * Figures.W + X];
										if (FMath::Max3(C.R, C.G, C.B) - FMath::Min3(C.R, C.G, C.B) > 24)
										{
											C = FColor::Black;
										}
									}
								}
								const FCaps C = MeasureCaps(Figures, In);
								const double V = C.Middle() - (In.Min.Y + In.Max.Y) / 2.0;
								TestTrue(FString::Printf(TEXT("%s: vitals numbers on their figures' middle (off %+.2f px)"), *At, V), C.bFound && FMath::Abs(V) <= 0.6);
								Centering.Add(FString::Printf(TEXT("Vitals numbers (%s) | %d | figures off %+.2f px"), *Bar->GetText(), Step, V));
							}
							CheckLines(TEXT("Check box label (Ignore Fellowship Requests)"), PersonalUICommunityOption::IgnoreFellowshipRequests);
						}
						else if (Which == EPersonalUICommunityPage::Friends)
						{
							const FIntRect H = RectOf(P->GetTableHead());
							const FIntRect B = RectOf(P->GetHeadBoxes()[0]);
							Measure(TEXT("Table head (Friend)"), FIntRect(B.Min.X - 2, H.Min.Y + 1, B.Max.X + 2, H.Max.Y - Css(2.f, Step)), H.Min.Y + Css(4.f, Step) + (Css(4.f + float(PersonalUISizes::TextLineCss), Step) - Css(4.f, Step)) / 2.0);
							const FIntRect R = RectOf(P->GetRow(0)), T = RectOf(P->GetRowCells(0)[0]);
							Measure(TEXT("Table row (a friend)"), FIntRect(T.Min.X - 2, R.Min.Y + 1, T.Min.X + Css(80.f, Step), R.Max.Y - 1), R.Min.Y + R.Height() / 2.0);
							Button(TEXT("Button (Send Tell)"), P->GetButton(TEXT("Send Tell")), false);
							Button(TEXT("Button, low (Add)"), P->GetButton(TEXT("Add")), true);
							LabelAt(0);
							CheckLines(TEXT("Check box label (Appear Offline)"), PersonalUICommunityOption::AppearOffline);
						}
						else
						{
							Button(TEXT("Button across the column (Squelch Character)"), P->GetButton(TEXT("Squelch Character")), false);
						}
					}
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
	All.Add(TEXT("Left out of the pixels: Create Fellowship (FellowshipNew), Leader and Dismiss (Fellowship): the cards draw them available, the decisions not available (empty name; no fellow selected)."));
	All.Add(TEXT("Places more than 2 px (thirds: 1 px) off at the other steps, and bars left out (reported):"));
	All.Append(Reported);
	All.Add(TEXT(""));
	All.Add(TEXT("The spacing rule (2026-11-28): filling boxes on the bottom line"));
	All.Append(SpacingLines);
	All.Add(TEXT(""));
	All.Add(TEXT("Table heads (2026-11-28)"));
	All.Append(Heads);
	// Vassals and Fellows: the same rectangle at each step (Allegiance, then Fellowship).
	for (int32 I = 0; I + 1 < ListRects.Num(); I += 2)
	{
		TestEqual(FString::Printf(TEXT("Vassals and Fellows the same rectangle (pair %d)"), I / 2 + 1), ListRects[I + 1], ListRects[I]);
	}
	FFileHelper::SaveStringArrayToFile(All, *(Out / TEXT("Summary.txt")));
	return true;
}

#endif
