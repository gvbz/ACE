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
#include "HAL/PlatformProcess.h"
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
#include "Widgets/SOverlay.h"
#include "UObject/StrongObjectPtr.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACETypes.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUILayoutResolver.h"
#include "UI/ACEUIResourceResolver.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUICharacter.h"
#include "Personal/UI/PersonalUICharacterModel.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, stage E1: the Character section's tests. The picture helpers are copies of the stage D ones
 * (PersonalUIBackpackTests.cpp), in this file's own namespace.
 */
namespace PersonalUICharacterTests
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

	/** A made-up cumulative experience table: rank r costs 10 * r more than the rank before (as the DAT's lists, cumulative). */
	TArray<int64> Table(int32 Ranks)
	{
		TArray<int64> T;
		T.Add(0);
		for (int32 R = 1; R <= Ranks; ++R)
		{
			T.Add(T.Last() + 10 * R);
		}
		return T;
	}

	/** The client's XpToNextFromList on a made-up table. */
	bool XpToNext(const TArray<int64>& List, int32 Spent, int32 RankCount, int64& Needed, int64& Max)
	{
		Needed = Max = 0;
		int32 Next = INDEX_NONE;
		for (int32 I = 0; I < List.Num(); ++I)
		{
			if (List[I] > Spent)
			{
				Next = I;
				break;
			}
		}
		if (Next == INDEX_NONE)
		{
			return true;
		}
		const int32 Target = FMath::Min(List.Num() - 1, Next + FMath::Max(1, RankCount) - 1);
		Needed = List[Target] - Spent;
		Max = FMath::Max<int64>(0, List.Last() - Spent);
		return true;
	}

	const TArray<int64>& AttributeTable() { static const TArray<int64> T = Table(190); return T; }
	const TArray<int64>& VitalTable() { static const TArray<int64> T = Table(196); return T; }
	const TArray<int64>& TrainedTable() { static const TArray<int64> T = Table(208); return T; }
	const TArray<int64>& SpecializedTable() { static const TArray<int64> T = Table(226); return T; }

	FACESkillInfo Skill(int32 Id, const TCHAR* Name, int32 Sac, int32 Base, int32 Current, int32 Ranks = 0)
	{
		FACESkillInfo S;
		S.SkillId = Id;
		S.Name = Name;
		S.AdvancementClass = Sac;
		S.Base = Base;
		S.Current = Current;
		S.Ranks = Ranks;
		S.XpSpent = int32(Sac >= 3 ? SpecializedTable()[FMath::Min(Ranks, 226)] : Sac == 2 ? TrainedTable()[FMath::Min(Ranks, 208)] : 0);
		return S;
	}

	/**
	 * The made-up character of the logic tests: as the references (level 251, Male Umbraen, NPK), Strength 185 points raised of 190
	 * (the +10 near the maximum), Endurance 100, Coordination at the maximum. Skills in each group, one inactive, one unusable.
	 */
	FACEPlayerVitals MakeVitals()
	{
		FACEPlayerVitals V;
		V.bValid = true;
		V.Level = 251;
		V.Gender = 1;
		V.HeritageGroup = 5;
		V.TemplateName = TEXT("Adventurer");
		V.PlayerKillerStatus = 0x02;
		V.TotalExperience = 122541689608;
		V.AvailableExperience = 68202023334;
		V.AvailableLuminance = 0;
		V.MaximumLuminance = 1500000;
		V.bHasLuminanceBalance = true;
		V.AvailableSkillCredits = 4;
		auto Attr = [&](int32& Value, int32& Start, int32& Ranks, int32& Spent, float& Add, int32 InStart, int32 InRanks, int32 Bonus)
		{
			Start = InStart;
			Ranks = InRanks;
			Value = InStart + InRanks;
			Spent = int32(AttributeTable()[InRanks]);
			Add = float(Bonus);
		};
		Attr(V.Strength, V.StrengthStart, V.StrengthRanks, V.StrengthXpSpent, V.StrengthEnchantAdd, 100, 185, 85);
		Attr(V.Endurance, V.EnduranceStart, V.EnduranceRanks, V.EnduranceXpSpent, V.EnduranceEnchantAdd, 100, 100, 247);
		Attr(V.Coordination, V.CoordinationStart, V.CoordinationRanks, V.CoordinationXpSpent, V.CoordinationEnchantAdd, 100, 190, 85);
		Attr(V.Quickness, V.QuicknessStart, V.QuicknessRanks, V.QuicknessXpSpent, V.QuicknessEnchantAdd, 60, 100, 245);
		Attr(V.Focus, V.FocusStart, V.FocusRanks, V.FocusXpSpent, V.FocusEnchantAdd, 90, 100, 240);
		Attr(V.Self, V.SelfStart, V.SelfRanks, V.SelfXpSpent, V.SelfEnchantAdd, 100, 100, 245);
		V.Health = 600;
		V.MaxHealth = 689;
		V.BaseMaxHealth = 500;
		V.HealthXpSpent = int32(VitalTable()[50]);
		V.Stamina = V.MaxStamina = 843;
		V.BaseMaxStamina = 700;
		V.StaminaXpSpent = int32(VitalTable()[60]);
		V.Mana = V.MaxMana = 776;
		V.BaseMaxMana = 600;
		V.ManaXpSpent = int32(VitalTable()[70]);
		V.Skills = {
			Skill(6, TEXT("Melee Defense"), 3, 416, 670, 100),
			Skill(14, TEXT("Arcane Lore"), 2, 226, 480, 80),
			Skill(24, TEXT("Run"), 2, 508, 762, 120),
			Skill(20, TEXT("Deception"), 1, 50, 50),
			Skill(19, TEXT("Assess Person"), 1, 15, 15),
			Skill(34, TEXT("Alchemy"), 1, 15, 15),
			Skill(1, TEXT("Axe"), 0, 0, 0),
		};
		// Information: born, enlightenment, masteries (melee and summoning), luminance and other augmentations, burden.
		V.StatQualityInts.Add(98, 1782660840);
		V.StatQualityInts.Add(390, 9);
		V.StatQualityInts.Add(354, 1);
		V.StatQualityInts.Add(362, 2);
		V.StatQualityInts.Add(333, 7);
		V.StatQualityInts.Add(339, 5);
		V.StatQualityInts.Add(219, 10);
		V.StatQualityInts.Add(246, 2);
		V.StatQualityInts.Add(229, 1);
		V.StatQualityInts.Add(234, 1);
		V.StatQualityInts.Add(294, 1);
		V.StatQualityInts.Add(309, 1);
		V.StatQualityInts.Add(224, 1);
		V.NumDeaths = 574;
		V.ChessRank = 1400;
		V.FishingSkill = 0;
		V.CarryingCapacityAugs = 5;
		return V;
	}

	PersonalUICharacterModel::FSource MakeSource()
	{
		PersonalUICharacterModel::FSource S;
		S.Name = TEXT("Character Name");
		S.DisplayTitle = 20;
		S.TitleIds = {10, 20, 0, 30};
		S.bBurdenKnown = true;
		S.Burden = 1000;
		S.SkillInfo = [](int32 Id, FString& Name, int32& Icon) { Icon = 0x06001000 + Id; return true; };
		S.TrainedCost = [](int32 Id, int32& Cost) { Cost = Id == 20 ? 4 : Id == 19 ? 2 : 6; return true; };
		S.MinLevel = [](int32 Id, int32& Level) { Level = Id == 34 ? 2 : 1; return true; };
		S.SkillTip = [](int32 Id) { return Id == 6 ? FString(TEXT("( (Coordination + Quickness) / 3 )\nHelps you avoid melee attacks.")) : FString::Printf(TEXT("Skill %d."), Id); };
		S.XpToNext = [](const FPersonalUICharacterStat& Stat, int32 Sac, int32 Ranks, int64& Needed, int64& Max)
		{
			const TArray<int64>& T = Stat.Kind == EPersonalUIStatKind::Attribute ? AttributeTable() : Stat.Kind == EPersonalUIStatKind::Vital ? VitalTable()
				: Sac >= 3 ? SpecializedTable() : TrainedTable();
			return XpToNext(T, Stat.XpSpent, Ranks, Needed, Max);
		};
		S.XpToLevel = [](int64, int32, int64& Needed, float& Share) { Needed = 2031075423; Share = 0.38f; return true; };
		S.TitleName = [](int32 Id) { return Id == 10 ? FString(TEXT("Bug Butcher")) : Id == 20 ? FString(TEXT("Adventurer")) : FString(TEXT("Annihilator")); };
		return S;
	}

	FPersonalUICharacterSnapshot MakeSnapshot()
	{
		FPersonalUICharacterSnapshot S;
		PersonalUICharacterModel::Read(MakeVitals(), MakeSource(), S);
		return S;
	}

	/** Everything sent and asked during a test, never the client. */
	struct FCharFixture
	{
		TArray<PersonalUICharacter::FSent> Sent;
		TArray<FPersonalUIConfirmForm> Asked;
		TFunction<void(const FString&)> Answer;
		bool bAskWorks = true;
		explicit FCharFixture(const TCHAR* Name)
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUICharacter") / (FString(Name) + TEXT(".windows.json")));
			PersonalUICharacter::SetSentForTests([this](const PersonalUICharacter::FSent& S) { Sent.Add(S); });
			PersonalUICharacter::SetAskForTests([this](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
			{
				if (!bAskWorks)
				{
					return false;
				}
				Asked.Add(Form);
				Answer = OnAnswer;
				return true;
			});
			PersonalUICharacter::SetNoPendingForTests(true);
			static const FSlateColorBrush Icon(FLinearColor(FColor(0x8a, 0x5a, 0x2a)));
			PersonalUICharacter::SetIconsForTests([](int32) { return &Icon; });
		}
		~FCharFixture()
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUICharacter::SetSentForTests(nullptr);
			PersonalUICharacter::SetAskForTests(nullptr);
			PersonalUICharacter::SetNoPendingForTests(false);
			PersonalUICharacter::SetIconsForTests(nullptr);
			PersonalUICharacter::SetSnapshotForTests(nullptr);
			PersonalUICharacter::ForgetClosedWindows();
			PersonalUIControls::SetListInPlaceForTests(false);
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
		}
	};

	int32 Section()
	{
		return PersonalUIMenu::FindSection(TEXT("Character"));
	}

	/** The page a window shows. */
	TSharedPtr<SPersonalUICharacterPage> PageOf(const FString& Id)
	{
		TSharedPtr<SPersonalUICharacterPage> Found;
		for (const TSharedRef<SPersonalUICharacterPage>& P : PersonalUICharacter::Pages())
		{
			if (P->GetWindowId() == Id)
			{
				Found = P;
			}
		}
		return Found;
	}

	FString Open(EPersonalUICharacterPage Page, bool bNew = true)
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
}

// ---------------------------------------------------------------------------------------------------------------------------
// Logic (-nullrhi)

// Every row and value of the made-up character, the groups and their order, the costs and the arrows' rules, training, titles and
// the Information rows (with and without a value).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICharacterModelTest, "ACE.Personal.UI.Character.Model",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICharacterModelTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICharacterTests;
	using namespace PersonalUICharacterModel;
	const FPersonalUICharacterSnapshot S = MakeSnapshot();
	// The left column.
	TestEqual(TEXT("name"), S.Name, FString(TEXT("Character Name")));
	TestEqual(TEXT("gender, heritage and display title"), S.HeaderLine(), FString(TEXT("Male Umbraen Adventurer")));
	TestEqual(TEXT("player killer status (NPK)"), S.PkStatus, FString(TEXT("Non-Player Killer")));
	TestEqual(TEXT("PK"), PkWords(0x04), FString(TEXT("Player Killer")));
	TestEqual(TEXT("PK Lite"), PkWords(0x40), FString(TEXT("Player Killer Lite")));
	TestEqual(TEXT("level"), S.Level, 251);
	TestTrue(TEXT("luminance 0 of 1,500,000"), S.bHasLuminance && S.Luminance == 0 && S.MaxLuminance == 1500000);
	TestEqual(TEXT("total XP"), Number(S.TotalXp), FString(TEXT("122,541,689,608")));
	TestEqual(TEXT("XP to next level"), Number(S.XpToNextLevel), FString(TEXT("2,031,075,423")));
	TestTrue(TEXT("the gold bar at 38%"), FMath::IsNearlyEqual(S.LevelShare, 0.38f));
	TestEqual(TEXT("unassigned experience"), S.Unassigned, int64(68202023334));
	TestEqual(TEXT("skill credits"), S.SkillCredits, 4);
	TestEqual(TEXT("numbers with commas"), Number(1234567), FString(TEXT("1,234,567")));
	TestEqual(TEXT("small numbers"), Number(23), FString(TEXT("23")));
	TestEqual(TEXT("the dash"), Dash(), FString::Chr(TCHAR(0x2013)));
	// Without a display title: retail's template name.
	{
		PersonalUICharacterModel::FSource NoTitle = MakeSource();
		NoTitle.DisplayTitle = 0;
		FPersonalUICharacterSnapshot T;
		Read(MakeVitals(), NoTitle, T);
		TestEqual(TEXT("no display title: the template name"), T.HeaderLine(), FString(TEXT("Male Umbraen Adventurer")));
	}

	// Attributes: retail's order, unbuffed and buffed.
	TArray<FString> Names, Values;
	for (const FPersonalUICharacterStat& A : S.Attributes)
	{
		Names.Add(A.Name);
		Values.Add(FString::Printf(TEXT("(%d) %d"), A.Unbuffed, A.Buffed));
	}
	TestEqual(TEXT("attributes in retail's order"), Join(Names), FString(TEXT("Strength, Endurance, Coordination, Quickness, Focus, Self")));
	TestEqual(TEXT("attribute values"), Join(Values), FString(TEXT("(285) 370, (200) 447, (290) 375, (160) 405, (190) 430, (200) 445")));
	TestEqual(TEXT("attribute icons are the retail panel's"), S.Attributes[1].IconDid, 0x060002C4);
	Names.Reset();
	Values.Reset();
	for (const FPersonalUICharacterStat& V : S.Vitals)
	{
		Names.Add(V.Name);
		Values.Add(FString::Printf(TEXT("%d/%d (%d)"), V.Current, V.Buffed, V.Unbuffed));
	}
	TestEqual(TEXT("vitals"), Join(Names), FString(TEXT("Health, Stamina, Mana")));
	TestEqual(TEXT("vital values"), Join(Values), FString(TEXT("600/689 (500), 843/843 (700), 776/776 (600)")));

	// Skills: retail's groups in order, names A to Z, the inactive one left out, the one that needs training unusable.
	TArray<FString> Groups;
	for (const TPair<EPersonalUISkillGroup, TArray<int32>>& G : SkillGroups(S))
	{
		TArray<FString> In;
		for (const int32 I : G.Value)
		{
			In.Add(S.Skills[I].Name);
		}
		Groups.Add(GroupName(G.Key) + TEXT(": ") + FString::Join(In, TEXT("/")));
	}
	TestEqual(TEXT("skill groups and order"), Join(Groups),
		FString(TEXT("Specialized Skills: Melee Defense, Trained Skills: Arcane Lore/Run, Untrained Skills: Assess Person/Deception, Unusable Skills: Alchemy")));
	TestEqual(TEXT("skill values"), FString::Printf(TEXT("(%d) %d"), S.FindStat(TEXT("skill:6"))->Unbuffed, S.FindStat(TEXT("skill:6"))->Buffed), FString(TEXT("(416) 670")));
	TestTrue(TEXT("the skill's tooltip is retail's (formula and description)"), S.FindStat(TEXT("skill:6"))->Tip.Contains(TEXT("Helps you avoid melee attacks.")));
	// Stage E1 1b (gvbz, 2026-11-27): no tooltip on an attribute or a vital row.
	TestEqual(TEXT("no tooltip text for an attribute"), S.FindStat(TEXT("attribute:2"))->Tip, FString());
	TestEqual(TEXT("no tooltip text for a vital"), S.FindStat(TEXT("vital:1"))->Tip, FString());
	{
		// A group with no skill is not shown.
		FACEPlayerVitals V = MakeVitals();
		V.Skills.RemoveAt(0);
		FPersonalUICharacterSnapshot T;
		Read(V, MakeSource(), T);
		TestEqual(TEXT("no specialized skill: that group is left out"), GroupName(SkillGroups(T)[0].Key), FString(TEXT("Trained Skills")));
		TestEqual(TEXT("three groups"), SkillGroups(T).Num(), 3);
	}

	// Costs: the next point and the next ten from the experience table.
	const TArray<int64>& A = AttributeTable();
	const FPersonalUICharacterStat* End = S.FindStat(TEXT("attribute:2"));
	TestEqual(TEXT("Endurance: the next point's cost"), End->NextCost, A[101] - A[100]);
	TestEqual(TEXT("Endurance: ten points' cost"), End->TenCost, A[110] - A[100]);
	TestEqual(TEXT("Endurance: +10 raises 10"), End->TenPoints, 10);
	const FPersonalUICharacterStat* Str = S.FindStat(TEXT("attribute:1"));
	TestEqual(TEXT("Strength 5 points below the maximum: +10 raises 5"), Str->TenPoints, 5);
	TestEqual(TEXT("Strength: +10 costs what is left"), Str->TenCost, A[190] - A[185]);
	const FPersonalUICharacterStat* Coord = S.FindStat(TEXT("attribute:4"));
	TestTrue(TEXT("Coordination at the maximum"), Coord->bAtMax && Coord->bCostKnown);

	// Raise by 1 and by 10: the whole cost or nothing, never past the maximum.
	{
		const FRaise One = PlanRaise(*End, S.Unassigned, 1), Ten = PlanRaise(*End, S.Unassigned, 10);
		TestTrue(TEXT("+1 sends the next point's cost"), One.bCan && One.Xp == End->NextCost && One.Points == 1);
		TestTrue(TEXT("+10 sends ten points' cost"), Ten.bCan && Ten.Xp == End->TenCost && Ten.Points == 10);
		const FRaise Near = PlanRaise(*Str, S.Unassigned, 10);
		TestTrue(TEXT("+10 near the maximum: 5 points, their cost"), Near.bCan && Near.Points == 5 && Near.Xp == A[190] - A[185]);
		TestFalse(TEXT("at the maximum: +1 not available"), PlanRaise(*Coord, S.Unassigned, 1).bCan);
		TestFalse(TEXT("at the maximum: +10 not available"), PlanRaise(*Coord, S.Unassigned, 10).bCan);
		TestFalse(TEXT("+1 not affordable"), PlanRaise(*End, End->NextCost - 1, 1).bCan);
		TestTrue(TEXT("+1 just affordable"), PlanRaise(*End, End->NextCost, 1).bCan);
		TestFalse(TEXT("+10 not affordable (raises nothing, as retail)"), PlanRaise(*End, End->TenCost - 1, 10).bCan);
		TestTrue(TEXT("+1 still affordable then"), PlanRaise(*End, End->TenCost - 1, 1).bCan);
		const FPersonalUICharacterStat* Deception = S.FindStat(TEXT("skill:20"));
		TestFalse(TEXT("an untrained skill is not raised with experience"), PlanRaise(*Deception, S.Unassigned, 1).bCan);
		TestFalse(TEXT("an unusable skill is not raised"), PlanRaise(*S.FindStat(TEXT("skill:34")), S.Unassigned, 1).bCan);
		TestTrue(TEXT("a specialized skill is raised"), PlanRaise(*S.FindStat(TEXT("skill:6")), S.Unassigned, 1).bCan);
		TestEqual(TEXT("a specialized skill uses the specialized table"), S.FindStat(TEXT("skill:6"))->NextCost, SpecializedTable()[101] - SpecializedTable()[100]);
		TestEqual(TEXT("a trained skill uses the trained table"), S.FindStat(TEXT("skill:14"))->NextCost, TrainedTable()[81] - TrainedTable()[80]);
		TestEqual(TEXT("a vital uses the vital table"), S.FindStat(TEXT("vital:1"))->NextCost, VitalTable()[51] - VitalTable()[50]);
	}
	// The XP to Raise bar: the unassigned experience against the next point's cost, full when affordable or at the maximum.
	TestTrue(TEXT("bar full when affordable"), FMath::IsNearlyEqual(RaiseShare(*End, S.Unassigned), 1.f));
	TestTrue(TEXT("bar at 62%"), FMath::IsNearlyEqual(RaiseShare(*End, FMath::RoundToInt64(End->NextCost * 0.62)), 0.62f, 0.01f));
	TestTrue(TEXT("bar empty with nothing"), FMath::IsNearlyEqual(RaiseShare(*End, 0), 0.f));
	TestTrue(TEXT("bar full at the maximum"), FMath::IsNearlyEqual(RaiseShare(*Coord, 0), 1.f));
	// Training.
	{
		const FPersonalUICharacterStat* Deception = S.FindStat(TEXT("skill:20"));
		TestEqual(TEXT("Deception: 4 credits to train"), Deception->TrainCost, 4);
		TestTrue(TEXT("trainable with 4 credits"), CanTrain(*Deception, 4));
		TestFalse(TEXT("not with 3"), CanTrain(*Deception, 3));
		TestFalse(TEXT("a trained skill is not trained again"), CanTrain(*S.FindStat(TEXT("skill:24")), 100));
		TestTrue(TEXT("a skill not usable untrained is trained like any untrained skill (2026-11-28)"), CanTrain(*S.FindStat(TEXT("skill:34")), 100));
		const FPersonalUIConfirmForm Form = PersonalUICharacter::TrainForm(*Deception);
		TestEqual(TEXT("the question"), Form.Text, FString(TEXT("Train <Name>Deception</> for 4 Skill Credits?")));
		TestEqual(TEXT("its buttons"), Join(Form.Buttons), FString(TEXT("Cancel, Train")));
		TestEqual(TEXT("Escape and the close box cancel"), Form.Cancel, FString(TEXT("Cancel")));
	}
	// Titles: alphabetical, 0 left out.
	TArray<FString> Titles;
	for (const FPersonalUICharacterTitle& T : S.Titles)
	{
		Titles.Add(T.Name);
	}
	TestEqual(TEXT("titles in alphabetical order"), Join(Titles), FString(TEXT("Adventurer, Annihilator, Bug Butcher")));
	TestEqual(TEXT("the display title"), S.DisplayTitleName(), FString(TEXT("Adventurer")));

	// Information: the card's groups, retail's rows.
	auto Rows = [](const TArray<FPersonalUICharacterInfoGroup>& G)
	{
		TArray<FString> Out;
		for (const FPersonalUICharacterInfoGroup& Group : G)
		{
			TArray<FString> R;
			for (const FPersonalUICharacterInfoRow& Row : Group.Rows)
			{
				R.Add(Row.Label + TEXT("=") + Row.Value);
			}
			Out.Add(Group.Heading + TEXT(": ") + FString::Join(R, TEXT("; ")));
		}
		return FString::Join(Out, TEXT(" | "));
	};
	const FString Left = Rows(S.InfoLeft), Right = Rows(S.InfoRight);
	AddInfo(TEXT("Information left: ") + Left);
	AddInfo(TEXT("Information right: ") + Right);
	TArray<FString> Headings;
	for (const FPersonalUICharacterInfoGroup& G : S.InfoLeft)
	{
		Headings.Add(G.Heading);
	}
	TestEqual(TEXT("the left groups"), Join(Headings), FString(TEXT("Character, Resistances, Innate Attributes, Masteries, Ranks, Burden")));
	TestTrue(TEXT("born: a date and time"), S.InfoLeft[0].Rows[0].Value.Contains(TEXT("/")) && (S.InfoLeft[0].Rows[0].Value.EndsWith(TEXT("AM")) || S.InfoLeft[0].Rows[0].Value.EndsWith(TEXT("PM"))));
	TestEqual(TEXT("time played: the client has no age (PropertyInt 125): the dash"), S.InfoLeft[0].Rows[1].Value, Dash());
	TestTrue(TEXT("deaths and enlightenment"), Left.Contains(TEXT("Deaths=574")) && Left.Contains(TEXT("Enlightenment Tiers=9")));
	TestTrue(TEXT("resistances from the unbuffed Strength and Endurance (285 + 200; 285 + 2 x 200 = 685: Resilient)"), Left.Contains(TEXT("Natural Resistances=Indomitable")) && Left.Contains(TEXT("Regeneration Bonus=Resilient")));
	TestTrue(TEXT("innate attributes"), Left.Contains(TEXT("Innate Attributes: Strength=100; Endurance=100; Coordination=100; Quickness=60; Focus=90; Self=100")));
	TestTrue(TEXT("masteries: only those set"), Left.Contains(TEXT("Masteries: Melee=Unarmed Weapons; Summoning=Necromancer")));
	TestTrue(TEXT("ranks"), Left.Contains(TEXT("Ranks: Chess Rank=1,400; Fishing Skill=0")));
	TestTrue(TEXT("burden"), Left.Contains(TEXT("Status=Not Overburdened; Might of the Seventh Mule=5 Times; Carrying Capacity=+100%")));
	TestTrue(TEXT("luminance: the base aura and the Seer's"), Right.Contains(TEXT("Aura of Valor=Damage Rating +5; Aura of Destruction=Seer Damage Rating +2; Aura of Mana Flow=Item Mana Use Rating +25")));
	TestTrue(TEXT("augmentations"), Right.Contains(TEXT("Augmentations: Innate Endurance=10 Times; Electric Resistance=2 Times; Pack Carrying Capacity=Augmented; Experience From Kills=+5%; Infused Creature Magic=No Foci Needed; Frenzy of the Slayer=Damage Rating +3")));
	TestTrue(TEXT("skills specialized by an essence"), Right.Contains(TEXT("Skills Specialized by Essence: Salvaging=Ciandra's Essence")));
	{
		FACEPlayerVitals V = MakeVitals();
		V.StatQualityInts.Add(125, 3 * 30 * 86400 + 7 * 86400 + 8 * 3600 + 59);
		V.AgeSeconds = 3 * 30 * 86400 + 7 * 86400 + 8 * 3600 + 59;
		V.StatQualityInts.Remove(98);
		V.StatQualityInts.Remove(333);
		V.StatQualityInts.Remove(339);
		PersonalUICharacterModel::FSource Src = MakeSource();
		Src.bBurdenKnown = false;
		FPersonalUICharacterSnapshot T;
		Read(V, Src, T);
		TestEqual(TEXT("time played: the three largest units"), T.InfoLeft[0].Rows[1].Value, FString(TEXT("3 Months 1 Week 8 Hours")));
		TestEqual(TEXT("born unknown: the dash"), T.InfoLeft[0].Rows[0].Value, Dash());
		TestEqual(TEXT("burden unknown: the dash"), T.InfoLeft.Last().Rows[0].Value, Dash());
		TestEqual(TEXT("no luminance augmentation: that group is left out"), T.InfoRight[0].Heading, FString(TEXT("Augmentations")));
	}
	TestEqual(TEXT("one second"), TimePlayed(1), FString(TEXT("1 Second")));
	TestEqual(TEXT("a day and an hour"), TimePlayed(86400 + 3600), FString(TEXT("1 Day 1 Hour")));
	return true;
}

// v176: an attribute's or a vital's raise cost comes from the ranks the server reports (Thwargle's TryGetStatRaiseCost on the DAT
// tables), not from the experience spent: a rank the server granted makes the next point dearer. At the training limit no raise.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICharacterRaiseCostTest, "ACE.Personal.UI.Character.RaiseCostFromRanks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPersonalUICharacterRaiseCostTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICharacterTests;
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UACEDatSubsystem> Owner(NewObject<UACEDatSubsystem>(Instance.Get()));
	UACEDatSubsystem* Dat = Owner.Get();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat->LoadDatDirectory(ACETestDatDirectory())))
	{
		return false;
	}
	FACEPlayerVitals V = MakeVitals();
	auto Snapshot = [&]()
	{
		PersonalUICharacterModel::FSource Source = MakeSource();
		Source.XpToNext = [Dat, &V](const FPersonalUICharacterStat& Stat, int32 Sac, int32 RankCount, int64& Needed, int64& Max)
		{
			return PersonalUICharacter::XpToNext(Dat, V, Stat, Sac, RankCount, Needed, Max);
		};
		FPersonalUICharacterSnapshot S;
		PersonalUICharacterModel::Read(V, Source, S);
		return S;
	};
	// Endurance (2) and Health (1) with 9 ranks granted and no experience spent.
	V.EnduranceRanks = 9;
	V.EnduranceXpSpent = 0;
	V.HealthRanks = 9;
	V.HealthXpSpent = 0;
	V.AvailableExperience = 68202023334;
	FPersonalUICharacterSnapshot S = Snapshot();
	for (const TCHAR* Key : {TEXT("attribute:2"), TEXT("vital:1")})
	{
		const bool bAttribute = FString(Key).StartsWith(TEXT("attribute"));
		const FPersonalUICharacterStat* Stat = S.FindStat(Key);
		if (!TestNotNull(Key, Stat))
		{
			return false;
		}
		int64 ByRanks = 0, ByRanksTen = 0, FromZero = 0;
		Dat->TryGetStatRaiseCost(V, bAttribute ? 2 : 0, bAttribute ? 0 : 1, ByRanks);
		Dat->TryGetStatRaiseCost(V, bAttribute ? 2 : 0, bAttribute ? 0 : 1, ByRanksTen, nullptr, 10);
		FACEPlayerVitals Zero = V;
		Zero.EnduranceRanks = Zero.HealthRanks = 0;
		Dat->TryGetStatRaiseCost(Zero, bAttribute ? 2 : 0, bAttribute ? 0 : 1, FromZero);
		TestTrue(FString::Printf(TEXT("%s: the cost table answers"), Key), Stat->bCostKnown && ByRanks > 0);
		TestTrue(FString::Printf(TEXT("%s: granted ranks make the next point dearer than the experience spent gives"), Key), ByRanks > FromZero);
		TestEqual(FString::Printf(TEXT("%s: the next point's cost is from the ranks"), Key), Stat->NextCost, ByRanks);
		TestEqual(FString::Printf(TEXT("%s: the +10 cost is from the ranks"), Key), Stat->TenCost, ByRanksTen);
		const PersonalUICharacterModel::FRaise One = PersonalUICharacterModel::PlanRaise(*Stat, S.Unassigned, 1);
		const PersonalUICharacterModel::FRaise Ten = PersonalUICharacterModel::PlanRaise(*Stat, S.Unassigned, 10);
		TestTrue(FString::Printf(TEXT("%s: +1 sends the cost from the ranks"), Key), One.bCan && One.Xp == ByRanks && One.Points == 1);
		TestTrue(FString::Printf(TEXT("%s: +10 sends the cost from the ranks"), Key), Ten.bCan && Ten.Xp == ByRanksTen && Ten.Points == 10);
	}
	// At the training limit (the DAT's last rank) with experience missing: cost 0, no raise.
	int32 Cap = 0;
	for (int64 Cost = 1; Cap < 1000; ++Cap)
	{
		FACEPlayerVitals At = V;
		At.EnduranceRanks = Cap;
		Dat->TryGetStatRaiseCost(At, 2, 0, Cost);
		if (Cost <= 0)
		{
			break;
		}
	}
	TestTrue(TEXT("The DAT gives an attribute training limit"), Cap > 10 && Cap < 1000);
	int32 VitalCap = 0;
	for (int64 Cost = 1; VitalCap < 1000; ++VitalCap)
	{
		FACEPlayerVitals At = V;
		At.HealthRanks = VitalCap;
		Dat->TryGetStatRaiseCost(At, 0, 1, Cost);
		if (Cost <= 0)
		{
			break;
		}
	}
	TestTrue(TEXT("The DAT gives a vital training limit"), VitalCap > 10 && VitalCap < 1000);
	V.EnduranceRanks = Cap;
	V.HealthRanks = VitalCap;
	S = Snapshot();
	for (const TCHAR* Key : {TEXT("attribute:2"), TEXT("vital:1")})
	{
		const FPersonalUICharacterStat* Stat = S.FindStat(Key);
		if (!TestNotNull(Key, Stat))
		{
			return false;
		}
		TestTrue(FString::Printf(TEXT("%s: at the limit"), Key), Stat->bCostKnown && Stat->bAtMax && Stat->NextCost == 0);
		TestFalse(FString::Printf(TEXT("%s: no +1 at the limit"), Key), PersonalUICharacterModel::PlanRaise(*Stat, S.Unassigned, 1).bCan);
		TestFalse(FString::Printf(TEXT("%s: no +10 at the limit"), Key), PersonalUICharacterModel::PlanRaise(*Stat, S.Unassigned, 10).bCan);
	}
	return true;
}

// The pages in main menu windows on the made-up character: rows and groups, selection (the first row when opened, kept, per page
// and window), the arrows (what is sent; near the maximum; not affordable; at the maximum), the bar, training and its question,
// an unusable skill, titles (order, select, button, double click), tooltips and live changes without reopening.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICharacterPageTest, "ACE.Personal.UI.Character.Page",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICharacterPageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICharacterTests;
	FCharFixture F(TEXT("Page"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUICharacterSnapshot S = MakeSnapshot();
	PersonalUICharacter::SetSnapshotForTests(&S);
	const FPersonalUICharacterStat* End = S.FindStat(TEXT("attribute:2"));

	// Attributes.
	const FString A = Open(EPersonalUICharacterPage::Attributes);
	TSharedPtr<SPersonalUICharacterPage> P = PageOf(A);
	if (!TestTrue(TEXT("the Attributes page"), P.IsValid() && P->GetPage() == EPersonalUICharacterPage::Attributes))
	{
		return false;
	}
	TestEqual(TEXT("Attributes: its groups"), Join(P->GetHeadingTexts()), FString(TEXT("Attributes, Vitals")));
	TestEqual(TEXT("Attributes: nine rows"), P->GetListRows().Num(), 9);
	TestEqual(TEXT("the first row is selected when the page opens"), P->GetSelectedKey(), FString(TEXT("attribute:1")));
	TestEqual(TEXT("the box shows it"), P->GetInsetForm(), FString(TEXT("trained")));
	TestEqual(TEXT("a row's label and value"), P->GetRow(TEXT("attribute:2"))->GetLabelText() + TEXT(" ") + P->GetRow(TEXT("attribute:2"))->GetValueText(), FString(TEXT("Endurance 447")));
	TestEqual(TEXT("a vital's value"), P->GetRow(TEXT("vital:1"))->GetValueText(), FString(TEXT("600/689")));
	{
		// Large values with commas, as the other numbers (the run's character has 100,009 health).
		FPersonalUICharacterSnapshot Big = S;
		Big.Vitals[0].Current = Big.Vitals[0].Buffed = 100009;
		PersonalUICharacter::SetSnapshotForTests(&Big);
		TestEqual(TEXT("a large vital with commas"), P->GetRow(TEXT("vital:1"))->GetValueText(), FString(TEXT("100,009/100,009")));
		PersonalUICharacter::SetSnapshotForTests(&S);
	}
	TestTrue(TEXT("every second row is banded (the palette's odd children)"), !P->GetListRows()[0]->IsBand() && P->GetListRows()[1]->IsBand() && P->GetListRows()[6]->IsBand());
	// UI fixes (gvbz, 2026-12-08): the Character pages' shaded rows are black at 60% (it was 28%).
	TestEqual(TEXT("UI fixes: a shaded row is black at 60%"), P->GetListRows()[1]->GetBandAlpha(), .6f);
	for (const TSharedPtr<SPersonalUICharacterRow>& Row : P->GetListRows())
	{
		TestEqual(TEXT("UI fixes: every row of the list at 60%"), Row->GetBandAlpha(), SPersonalUICharacterRow::CharacterBandAlpha);
	}
	TestEqual(TEXT("left column: luminance"), P->GetLeftRows()[0]->GetValueText(), FString(TEXT("0 / 1,500,000")));
	TestEqual(TEXT("left column: total XP"), P->GetLeftRows()[1]->GetValueText(), FString(TEXT("122,541,689,608")));
	TestEqual(TEXT("left column: XP to next level"), P->GetLeftRows()[2]->GetValueText(), FString(TEXT("2,031,075,423")));
	TestEqual(TEXT("the gold bar's percentage"), P->GetLevelMeter()->GetLeftString(), FString(TEXT("38%")));
	// Stage E1 1b: no tooltip on an attribute or a vital row; the bar only while there is something to scroll.
	TestTrue(TEXT("no tooltip on an attribute row"), P->TipFor(P->GetRow(TEXT("attribute:2"))).IsEmpty() && !P->ShowTipFor(P->GetRow(TEXT("attribute:2"))));
	TestTrue(TEXT("no tooltip on a vital row"), P->TipFor(P->GetRow(TEXT("vital:1"))).IsEmpty() && !P->ShowTipFor(P->GetRow(TEXT("vital:1"))));
	TestFalse(TEXT("the tooltip did not open"), P->GetTipAnchor()->IsOpen());
	P->SlatePrepass(1.f);
	TestFalse(TEXT("Attributes: the nine rows fit, no bar"), P->GetScrollBox()->IsNeeded());
	P->GetRow(TEXT("attribute:2"))->Click();
	TestEqual(TEXT("a click selects a row"), P->GetSelectedKey(), FString(TEXT("attribute:2")));
	TestEqual(TEXT("the box's rows"), P->GetInsetRows()[0]->GetLabelText() + TEXT("=") + P->GetInsetRows()[0]->GetValueText() + TEXT(", ") + P->GetInsetRows()[1]->GetLabelText() + TEXT("=") + P->GetInsetRows()[1]->GetValueText(),
		FString(TEXT("Unassigned Experience=68,202,023,334, Skill Credits Available=4")));
	TestEqual(TEXT("XP to Raise shows the next point's cost"), P->GetRaiseMeter()->GetRightString(), PersonalUICharacterModel::Number(End->NextCost));
	TestTrue(TEXT("the bar is full when affordable"), FMath::IsNearlyEqual(P->GetRaiseMeter()->GetShare(), 1.f));
	TestTrue(TEXT("both arrows available"), P->GetRaiseOne()->IsAvailable() && P->GetRaiseTen()->IsAvailable());
	TestEqual(TEXT("the +10 arrow has its label"), P->GetRaiseTen()->IsTen(), true);
	P->GetRaiseOne()->Click();
	P->GetRaiseTen()->Click();
	if (TestEqual(TEXT("two raises sent"), F.Sent.Num(), 2))
	{
		TestTrue(TEXT("+1: RaiseAttribute 2 with the next point's cost"), F.Sent[0].What == TEXT("RaiseAttribute") && F.Sent[0].Id == 2 && F.Sent[0].Amount == End->NextCost);
		TestTrue(TEXT("+10: with ten points' cost"), F.Sent[1].What == TEXT("RaiseAttribute") && F.Sent[1].Id == 2 && F.Sent[1].Amount == End->TenCost);
	}
	F.Sent.Reset();
	{
		// Stage E1 1b: no wait after a raise (the waits of training and titles are on). Clicks in a row each send at once, from the
		// character as the client has it then (before the server answers: the same cost again, as retail's RaiseSelectedStat).
		PersonalUICharacter::SetNoPendingForTests(false);
		for (int32 I = 0; I < 3; ++I)
		{
			TestTrue(FString::Printf(TEXT("click %d: +1 available at once"), I + 1), P->GetRaiseOne()->IsAvailable());
			P->GetRaiseOne()->Click();
		}
		P->GetRaiseTen()->Click();
		P->GetRaiseTen()->Click();
		TestEqual(TEXT("five clicks in a row: five sends"), F.Sent.Num(), 5);
		bool bSame = F.Sent.Num() == 5;
		for (int32 I = 0; bSame && I < 5; ++I)
		{
			bSame = F.Sent[I].Id == 2 && F.Sent[I].Amount == (I < 3 ? End->NextCost : End->TenCost);
		}
		TestTrue(TEXT("each from the state at that moment (the same cost again)"), bSame);
		TestFalse(TEXT("raises never wait"), PersonalUICharacter::IsPending(TEXT("attribute:2")));
		PersonalUICharacter::SetNoPendingForTests(true);
		F.Sent.Reset();
	}
	P->GetRow(TEXT("attribute:1"))->Click();
	P->GetRaiseTen()->Click();
	TestTrue(TEXT("+10 near the maximum: the cost of the 5 points left"), F.Sent.Num() == 1 && F.Sent[0].Amount == AttributeTable()[190] - AttributeTable()[185]);
	F.Sent.Reset();
	P->GetRow(TEXT("attribute:4"))->Click();
	TestFalse(TEXT("at the maximum: +1 drawn not available"), P->GetRaiseOne()->IsAvailable());
	TestEqual(TEXT("at the maximum: raise_disabled"), P->GetRaiseOne()->GetPieceName(), FName(TEXT("raise_disabled")));
	TestTrue(TEXT("at the maximum: the bar is full"), FMath::IsNearlyEqual(P->GetRaiseMeter()->GetShare(), 1.f));
	TestEqual(TEXT("at the maximum: no cost"), P->GetRaiseMeter()->GetRightString(), FString());
	P->GetRaiseOne()->Click();
	P->GetRaiseTen()->Click();
	TestEqual(TEXT("at the maximum: nothing sent"), F.Sent.Num(), 0);
	P->GetRow(TEXT("vital:1"))->Click();
	P->GetRaiseOne()->Click();
	TestTrue(TEXT("a vital is raised the same way: RaiseVital 1"), F.Sent.Num() == 1 && F.Sent[0].What == TEXT("RaiseVital") && F.Sent[0].Id == 1);
	F.Sent.Reset();
	// Not affordable: the arrows stay in place, drawn not available.
	{
		FPersonalUICharacterSnapshot Poor = S;
		Poor.Unassigned = End->NextCost - 1;
		PersonalUICharacter::SetSnapshotForTests(&Poor);
		P->GetRow(TEXT("attribute:2"))->Click();
		TestFalse(TEXT("not affordable: +1 not available"), P->GetRaiseOne()->IsAvailable());
		TestFalse(TEXT("not affordable: +10 not available"), P->GetRaiseTen()->IsAvailable());
		TestTrue(TEXT("not affordable: the bar's share is the experience against the cost"), FMath::IsNearlyEqual(P->GetRaiseMeter()->GetShare(), float(double(Poor.Unassigned) / End->NextCost), 0.001f));
		P->GetRaiseOne()->Click();
		TestEqual(TEXT("not affordable: nothing sent"), F.Sent.Num(), 0);
		Poor.Unassigned = End->NextCost;
		PersonalUICharacter::SetSnapshotForTests(&Poor);
		TestTrue(TEXT("one point affordable: +1 available, +10 not"), P->GetRaiseOne()->IsAvailable() && !P->GetRaiseTen()->IsAvailable());
		PersonalUICharacter::SetSnapshotForTests(&S);
	}

	// Skills: groups, selection per page, training.
	PersonalUIMenu::OnPageTab(A, int32(EPersonalUICharacterPage::Skills));
	P = PageOf(A);
	TestEqual(TEXT("Skills: groups in retail's order"), Join(P->GetHeadingTexts()), FString(TEXT("Specialized Skills, Trained Skills, Untrained Skills, Unusable Skills")));
	TestEqual(TEXT("Skills: the first row selected"), P->GetSelectedKey(), FString(TEXT("skill:6")));
	P->GetRow(TEXT("skill:24"))->Click();
	PersonalUIMenu::OnPageTab(A, int32(EPersonalUICharacterPage::Attributes));
	TestEqual(TEXT("back on Attributes: its selection is kept"), PageOf(A)->GetSelectedKey(), FString(TEXT("attribute:2")));
	PersonalUIMenu::OnPageTab(A, int32(EPersonalUICharacterPage::Skills));
	P = PageOf(A);
	TestEqual(TEXT("back on Skills: its selection is kept (per page)"), P->GetSelectedKey(), FString(TEXT("skill:24")));
	{
		const FString B = Open(EPersonalUICharacterPage::Attributes);
		TestEqual(TEXT("another window: its own selection (the first row)"), PageOf(B)->GetSelectedKey(), FString(TEXT("attribute:1")));
		PersonalUIMenu::Close(B, TEXT("test"));
		PersonalUICharacter::ForgetClosedWindows();
		TestEqual(TEXT("a closed window's selection is forgotten"), PersonalUICharacter::SelectedKey(B, EPersonalUICharacterPage::Attributes), FString());
	}
	P->GetRaiseOne()->Click();
	TestTrue(TEXT("a trained skill: RaiseSkill 24"), F.Sent.Num() == 1 && F.Sent[0].What == TEXT("RaiseSkill") && F.Sent[0].Id == 24);
	F.Sent.Reset();
	P->GetRow(TEXT("skill:20"))->Click();
	TestEqual(TEXT("an untrained skill: the training box"), P->GetInsetForm(), FString(TEXT("untrained")));
	TestTrue(TEXT("an untrained skill: one arrow"), P->GetTrain().IsValid() && !P->GetRaiseOne().IsValid() && !P->GetRaiseTen().IsValid());
	TestEqual(TEXT("its rows"), P->GetInsetRows()[0]->GetLabelText() + TEXT("=") + P->GetInsetRows()[0]->GetValueText(), FString(TEXT("Skill Credits to Train=4")));
	TestTrue(TEXT("train available with 4 credits"), P->GetTrain()->IsAvailable());
	P->GetTrain()->Click();
	TestTrue(TEXT("training asks first"), F.Asked.Num() == 1 && F.Asked[0].Text == TEXT("Train <Name>Deception</> for 4 Skill Credits?") && F.Sent.Num() == 0);
	TestFalse(TEXT("while asking, the arrow waits"), P->GetTrain()->IsAvailable());
	F.Answer(TEXT("Train"));
	TestTrue(TEXT("Train: TrainSkill 20 with 4 credits"), F.Sent.Num() == 1 && F.Sent[0].What == TEXT("TrainSkill") && F.Sent[0].Id == 20 && F.Sent[0].Amount == 4);
	F.Sent.Reset();
	for (const TCHAR* Answer : {TEXT("Cancel"), TEXT("escape"), TEXT("close")})
	{
		P->GetTrain()->Click();
		TestTrue(FString::Printf(TEXT("%s: nothing sent"), Answer), PersonalUICharacter::AnswerQuestion(Answer) && F.Sent.Num() == 0 && !PersonalUICharacter::IsQuestionOpen());
	}
	{
		// The real ConfirmWindow: Escape and the close box answer Cancel.
		FString Got;
		const TSharedRef<SPersonalUIConfirm> Q = SNew(SPersonalUIConfirm).Form(PersonalUICharacter::TrainForm(*S.FindStat(TEXT("skill:20"))))
			.OnAnswer(FOnPersonalUIConfirmAnswer::CreateLambda([&Got](const FString& B) { Got = B; }));
		TestEqual(TEXT("the window's buttons"), Q->GetButtons().Num(), 2);
		Q->AnswerCancel(TEXT("escape"));
		TestEqual(TEXT("the window: Escape answers Cancel"), Got, FString(TEXT("Cancel")));
		Got.Reset();
		Q->AnswerClose();
		TestEqual(TEXT("the window: the close box answers Cancel"), Got, FString(TEXT("Cancel")));
	}
	{
		FPersonalUICharacterSnapshot Few = S;
		Few.SkillCredits = 3;
		PersonalUICharacter::SetSnapshotForTests(&Few);
		TestFalse(TEXT("not enough credits: the arrow is not available"), P->GetTrain()->IsAvailable());
		P->GetTrain()->Click();
		TestEqual(TEXT("not enough credits: nothing asked"), F.Asked.Num(), 4);
		PersonalUICharacter::SetSnapshotForTests(&S);
	}
	P->GetRow(TEXT("skill:34"))->Click();
	TestEqual(TEXT("a skill not usable untrained: the untrained form (2026-11-28)"), P->GetInsetForm(), FString(TEXT("untrained")));
	TestTrue(TEXT("a skill not usable untrained: the train arrow, no raise"), P->GetTrain().IsValid() && !P->GetRaiseOne().IsValid());

	{
		// Stage E1 1b: a long Skills list shows its bar; the short one shows none.
		P->SlatePrepass(1.f);
		TestFalse(TEXT("Skills: six rows fit, no bar"), P->GetScrollBox()->IsNeeded());
		FPersonalUICharacterSnapshot Long = S;
		for (int32 I = 0; I < 20; ++I)
		{
			FPersonalUICharacterStat Extra = Long.Skills[1];
			Extra.Id = 500 + I;
			Extra.Name = FString::Printf(TEXT("Extra Skill %02d"), I);
			Long.Skills.Insert(Extra, 2);
		}
		PersonalUICharacter::SetSnapshotForTests(&Long);
		P->SlatePrepass(1.f);
		TestTrue(TEXT("Skills: 26 rows do not fit, the bar shows"), P->GetScrollBox()->IsNeeded());
		PersonalUICharacter::SetSnapshotForTests(&S);
		P->SlatePrepass(1.f);
	}
	// Tooltips: retail's text for a skill row.
	TestTrue(TEXT("a skill's tooltip"), P->TipFor(P->GetRow(TEXT("skill:6"))).Contains(TEXT("Helps you avoid melee attacks.")));
	TestTrue(TEXT("the tooltip opens"), P->ShowTipFor(P->GetRow(TEXT("skill:6"))) && P->GetTipAnchor()->IsOpen());
	P->GetTipAnchor()->Close();

	// Live: a level, a buff and experience gained show without reopening (the same rows, no rebuild).
	{
		const int32 Built = P->GetRowsBuilt();
		FPersonalUICharacterSnapshot Later = S;
		Later.Level = 252;
		Later.TotalXp += 5000;
		Later.Unassigned += 5000;
		for (FPersonalUICharacterStat& Sk : Later.Skills)
		{
			if (Sk.Id == 6)
			{
				Sk.Buffed += 10;
			}
		}
		PersonalUICharacter::SetSnapshotForTests(&Later);
		P->GetRow(TEXT("skill:6"))->Click();
		TestEqual(TEXT("live: the level"), P->GetShown().Level, 252);
		TestEqual(TEXT("live: total XP in the left column"), P->GetLeftRows()[1]->GetValueText(), PersonalUICharacterModel::Number(Later.TotalXp));
		TestEqual(TEXT("live: the buffed value"), P->GetRow(TEXT("skill:6"))->GetValueText(), FString(TEXT("680")));
		TestEqual(TEXT("live: unassigned experience"), P->GetInsetRows()[0]->GetValueText(), PersonalUICharacterModel::Number(Later.Unassigned));
		TestEqual(TEXT("live: no rows built again"), P->GetRowsBuilt(), Built);
		FPersonalUICharacterSnapshot Trained = Later;
		for (FPersonalUICharacterStat& Sk : Trained.Skills)
		{
			if (Sk.Id == 20)
			{
				Sk.Group = EPersonalUISkillGroup::Trained;
			}
		}
		Trained.Skills.Sort([](const FPersonalUICharacterStat& X, const FPersonalUICharacterStat& Y) { return X.Group != Y.Group ? uint8(X.Group) < uint8(Y.Group) : X.Name < Y.Name; });
		PersonalUICharacter::SetSnapshotForTests(&Trained);
		TestTrue(TEXT("live: a skill trained moves to its group (the list is made again)"), P->GetRowsBuilt() > Built && P->GetRowKeys().IndexOfByKey(FString(TEXT("skill:20"))) < P->GetRowKeys().IndexOfByKey(FString(TEXT("skill:19"))));
		PersonalUICharacter::SetSnapshotForTests(&S);
	}

	// Titles.
	PersonalUIMenu::OnPageTab(A, int32(EPersonalUICharacterPage::Titles));
	P = PageOf(A);
	TestEqual(TEXT("titles: alphabetical"), P->GetTitleIds().Num() == 3 ? FString::Printf(TEXT("%d %d %d"), P->GetTitleIds()[0], P->GetTitleIds()[1], P->GetTitleIds()[2]) : FString(), FString(TEXT("20 30 10")));
	TestEqual(TEXT("titles: the display title at the top right"), P->GetCurrentTitleText(), FString(TEXT("Adventurer")));
	TestEqual(TEXT("titles: the display title selected at first"), P->GetSelectedTitle(), 20);
	TestFalse(TEXT("titles: the button not available on the display title"), P->IsSetAvailable());
	P->GetTitleRows()[2]->Click();
	TestEqual(TEXT("titles: a click selects"), P->GetSelectedTitle(), 10);
	TestTrue(TEXT("titles: the button available"), P->IsSetAvailable());
	FPlatformProcess::Sleep(0.6f);
	P->GetSetButton()->Click();
	TestTrue(TEXT("Set as Display Title: SetTitle 10"), F.Sent.Num() == 1 && F.Sent[0].What == TEXT("SetTitle") && F.Sent[0].Id == 10);
	F.Sent.Reset();
	FPlatformProcess::Sleep(0.6f);
	P->GetTitleRows()[1]->Click();
	TestEqual(TEXT("one click: nothing set"), F.Sent.Num(), 0);
	P->GetTitleRows()[1]->Click();
	TestTrue(TEXT("a double click sets it: SetTitle 30"), F.Sent.Num() == 1 && F.Sent[0].Id == 30);
	F.Sent.Reset();
	FPlatformProcess::Sleep(0.6f);
	P->GetTitleRows()[0]->Click();
	TestFalse(TEXT("the display title selected: the button not available"), P->IsSetAvailable());
	P->GetSetButton()->Click();
	TestEqual(TEXT("and does nothing"), F.Sent.Num(), 0);

	// Information.
	PersonalUIMenu::OnPageTab(A, int32(EPersonalUICharacterPage::Information));
	P = PageOf(A);
	TestTrue(TEXT("Information: the left and the right box"), P->GetScrollBox(0).IsValid() && P->GetScrollBox(1).IsValid());
	TestEqual(TEXT("Information: deaths"), P->GetInfoValue(TEXT("Deaths")), FString(TEXT("574")));
	TestEqual(TEXT("Information: a row the client has no value for"), P->GetInfoValue(TEXT("Time Played")), PersonalUICharacterModel::Dash());
	return true;
}

// The takeover with the retail interface: with the new interface on, retail's Attributes, Skills and Titles pages never open;
// their key, tabs and the toolbar's button open the new page. With it off, everything is as before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICharacterTakeoverTest, "ACE.Personal.UI.Character.Takeover",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICharacterTakeoverTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICharacterTests;
	FCharFixture F(TEXT("Takeover"));
	FPersonalUICharacterSnapshot S = MakeSnapshot();
	PersonalUICharacter::SetSnapshotForTests(&S);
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
	const TCHAR* Skills = TEXT("SkillManagementPanel_Field");
	auto FrontShows = [&](EPersonalUICharacterPage Page)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		return !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == Section() && PersonalUIMenu::PageOf(Front) == int32(Page);
	};

	PersonalUIMenu::RegisterKeys();
	FPersonalNewInterface::SetActive(true);
	TestEqual(TEXT("nine retail pages taken over: the inventory, the skill panel, Character Information, (stage E2) the spell panel, (stage E3) the Quests panel and the book window and (stage E4) the social panel, (stage E5) the options panel, (map build 2) the World panel"), FPersonalNewInterface::NumTakeovers(), 9);
	// Stage E1 1b: the burden indicator's click (its page is retail's Character Information): nothing opens.
	TestTrue(TEXT("the burden indicator is clicked"), FPersonalNewInterface::ClickRetailElement(Binder, TEXT("BurdenIndicator")));
	TestFalse(TEXT("the burden indicator: retail's Character Information does not open"), Visible(Panel) && Visible(TEXT("CharacterInfoPanel_Field")));
	TestEqual(TEXT("the burden indicator: no main menu window opens"), PersonalUIMenu::OpenWindows().Num(), 0);
	FPersonalNewInterface::ClickRetailElement(Binder, TEXT("BurdenIndicator"));
	TestFalse(TEXT("the burden indicator again: still nothing"), (Visible(Panel) && Visible(TEXT("CharacterInfoPanel_Field"))) || PersonalUIMenu::OpenWindows().Num() > 0);
	struct FCase { const TCHAR* Tab; EPersonalUICharacterPage Page; };
	for (const FCase& C : {FCase{TEXT("AttributePage"), EPersonalUICharacterPage::Attributes}, FCase{TEXT("SkillPage"), EPersonalUICharacterPage::Skills},
		FCase{TEXT("CharacterTitlePage"), EPersonalUICharacterPage::Titles}})
	{
		Binder->ToggleGameplayPanel(Skills, C.Tab);
		TestFalse(FString::Printf(TEXT("%s: the retail panel stays closed"), C.Tab), Visible(Panel) && Visible(Skills));
		TestTrue(FString::Printf(TEXT("%s: the new page shows"), C.Tab), FrontShows(C.Page));
		Binder->ToggleGameplayPanel(Skills, C.Tab);
		TestTrue(FString::Printf(TEXT("%s again: it closes"), C.Tab), PersonalUIMenu::OpenWindows().Num() == 0);
	}
	// The toolbar's button (ShowPanelPage, no tab): the section as its key opens it; a window on the section comes to the front.
	Binder->OpenGameplayPanel(Skills);
	TestFalse(TEXT("the toolbar's button: the retail panel stays closed"), Visible(Panel) && Visible(Skills));
	TestTrue(TEXT("the toolbar's button: Skills (the Character key's page)"), FrontShows(EPersonalUICharacterPage::Skills));
	PersonalUIMenu::OnPageTab(PersonalUIMenu::FrontWindow(), int32(EPersonalUICharacterPage::Titles));
	Binder->OpenGameplayPanel(Skills);
	TestTrue(TEXT("the toolbar's button with the section open: it stays on its page"), FrontShows(EPersonalUICharacterPage::Titles) && PersonalUIMenu::OpenWindows().Num() == 1);
	PersonalUIMenu::CloseAll(TEXT("test"));

	// With the new interface off: retail's panel as before.
	FPersonalNewInterface::SetActive(false);
	Binder->ToggleGameplayPanel(Skills, TEXT("SkillPage"));
	TestTrue(TEXT("new interface off: the retail skill panel opens"), Visible(Panel) && Visible(Skills));
	TestEqual(TEXT("new interface off: no main menu window"), PersonalUIMenu::OpenWindows().Num(), 0);
	Binder->ToggleGameplayPanel(Skills, TEXT("SkillPage"));
	TestFalse(TEXT("new interface off: and closes"), Visible(Panel));
	FPersonalNewInterface::ClickRetailElement(Binder, TEXT("BurdenIndicator"));
	TestTrue(TEXT("new interface off: the burden indicator opens retail's Character Information"), Visible(Panel) && Visible(TEXT("CharacterInfoPanel_Field")));
	FPersonalNewInterface::ClickRetailElement(Binder, TEXT("BurdenIndicator"));
	TestFalse(TEXT("new interface off: and closes it again"), Visible(Panel));
	PersonalUIMenu::UnregisterKeys();
	return true;
}


// ---------------------------------------------------------------------------------------------------------------------------
// Pictures (-RenderOffscreen)

namespace PersonalUICharacterTests
{
	struct FRefRow
	{
		FString Label;
		FRefRect Rect;
		bool bIcon = false;
		FRefRect Icon;
		TArray<FString> Values;
		TArray<FRefRect> ValueRects;
		bool bSelected = false;
	};

	TArray<FRefRow> RefRows(const TSharedPtr<FJsonObject>& Page)
	{
		TArray<FRefRow> Out;
		const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
		if (!Page || !Page->TryGetArrayField(TEXT("stat_rows"), Rows))
		{
			return Out;
		}
		auto Rect = [](const TArray<TSharedPtr<FJsonValue>>& A) { return FRefRect{A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber(), A[3]->AsNumber()}; };
		for (const TSharedPtr<FJsonValue>& V : *Rows)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			FRefRow R;
			R.Label = O->GetStringField(TEXT("label"));
			R.Rect = Rect(O->GetArrayField(TEXT("rect")));
			const TArray<TSharedPtr<FJsonValue>>* Icon = nullptr;
			if (O->TryGetArrayField(TEXT("icon"), Icon) && Icon->Num() == 4)
			{
				R.bIcon = true;
				R.Icon = Rect(*Icon);
			}
			for (const TSharedPtr<FJsonValue>& Each : O->GetArrayField(TEXT("values")))
			{
				R.Values.Add(Each->AsObject()->GetStringField(TEXT("text")));
				R.ValueRects.Add(Rect(Each->AsObject()->GetArrayField(TEXT("rect"))));
			}
			R.bSelected = O->GetBoolField(TEXT("selected"));
			Out.Add(R);
		}
		return Out;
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

	int32 Parse(const FString& Text)
	{
		return FCString::Atoi(*Text.Replace(TEXT("("), TEXT("")).Replace(TEXT(")"), TEXT("")).Replace(TEXT(","), TEXT("")));
	}

	/** A made-up snapshot laid out as a reference: its rows, groups, titles and Information rows from character_rects.json (100%). */
	FPersonalUICharacterSnapshot FromReference(const FString& Name, const TSharedPtr<FJsonObject>& Page, FString& OutSelected)
	{
		FPersonalUICharacterSnapshot S = MakeSnapshot();
		S.SkillCredits = 1;
		const TArray<FRefRow> Rows = RefRows(Page);
		const TArray<FRefText> Headings = RefTexts(Page, TEXT("headings"), TEXT("text"));
		auto HeadingAbove = [&Headings](const FRefRect& R, double MaxX)
		{
			FString Found;
			double Best = -1e9;
			for (const FRefText& H : Headings)
			{
				if (H.Rect.Y < R.Y && H.Rect.Y > Best && FMath::Abs(H.Rect.X - R.X) < 20.0 && H.Rect.X < MaxX)
				{
					Best = H.Rect.Y;
					Found = H.Text;
				}
			}
			return Found;
		};
		auto Costed = [](FPersonalUICharacterStat& Stat)
		{
			// As drawn in the reference: available arrows (the cost is affordable).
			Stat.bCostKnown = true;
			Stat.NextCost = 23;
			Stat.TenCost = 300;
			Stat.TenPoints = 10;
			Stat.MaxSpend = 1000000;
		};
		if (Name == TEXT("Character_Attributes"))
		{
			S.Attributes.Reset();
			S.Vitals.Reset();
			const int32 AttrIds[] = {1, 2, 4, 3, 5, 6};
			const int32 VitalIds[] = {1, 3, 5};
			for (const FRefRow& R : Rows)
			{
				if (!R.bIcon)
				{
					continue;
				}
				FPersonalUICharacterStat Stat;
				Stat.Name = R.Label;
				Stat.IconDid = 1;
				if (HeadingAbove(R.Rect, 1e9) == TEXT("Vitals"))
				{
					Stat.Kind = EPersonalUIStatKind::Vital;
					Stat.Id = VitalIds[FMath::Min(S.Vitals.Num(), 2)];
					FString Cur, Max;
					R.Values[0].Split(TEXT("/"), &Cur, &Max);
					Stat.Current = Parse(Cur);
					Stat.Buffed = Parse(Max);
					Stat.Unbuffed = Stat.Buffed;
					Costed(Stat);
					S.Vitals.Add(Stat);
				}
				else
				{
					Stat.Kind = EPersonalUIStatKind::Attribute;
					Stat.Id = AttrIds[FMath::Min(S.Attributes.Num(), 5)];
					Stat.Unbuffed = Parse(R.Values[0]);
					Stat.Buffed = Parse(R.Values[1]);
					Costed(Stat);
					S.Attributes.Add(Stat);
				}
				if (R.bSelected)
				{
					OutSelected = Stat.Key();
				}
			}
		}
		else if (Name.StartsWith(TEXT("Character_Skills")))
		{
			S.Skills.Reset();
			for (const FRefRow& R : Rows)
			{
				if (!R.bIcon)
				{
					continue;
				}
				const FString Heading = HeadingAbove(R.Rect, 1e9);
				FPersonalUICharacterStat Stat;
				Stat.Kind = EPersonalUIStatKind::Skill;
				Stat.IconDid = 1;
				Stat.Id = 100 + S.Skills.Num();
				Stat.Name = R.Label;
				Stat.Unbuffed = Parse(R.Values[0]);
				Stat.Buffed = Parse(R.Values[1]);
				Stat.Group = Heading.StartsWith(TEXT("Specialized")) ? EPersonalUISkillGroup::Specialized : Heading.StartsWith(TEXT("Trained")) ? EPersonalUISkillGroup::Trained
					: Heading.StartsWith(TEXT("Untrained")) ? EPersonalUISkillGroup::Untrained : EPersonalUISkillGroup::Unusable;
				Stat.TrainCost = 4;
				if (Stat.IsRaisedWithXp())
				{
					Costed(Stat);
				}
				S.Skills.Add(Stat);
				if (R.bSelected)
				{
					OutSelected = Stat.Key();
				}
			}
		}
		else if (Name == TEXT("Character_Titles"))
		{
			S.Titles.Reset();
			for (const FRefText& T : RefTexts(Page, TEXT("list_rows"), TEXT("text")))
			{
				S.Titles.Add({S.Titles.Num() + 1, T.Text});
				if (T.Text == TEXT("Adventurer"))
				{
					S.DisplayTitle = S.Titles.Last().Id;
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (Page->TryGetArrayField(TEXT("list_rows"), List))
			{
				for (int32 I = 0; I < List->Num(); ++I)
				{
					if ((*List)[I]->AsObject()->GetBoolField(TEXT("selected")))
					{
						OutSelected = FString::FromInt(I + 1);
					}
				}
			}
		}
		else
		{
			S.InfoLeft.Reset();
			S.InfoRight.Reset();
			TArray<FRefText> Sorted = Headings;
			Sorted.Sort([](const FRefText& A, const FRefText& B) { return A.Rect.Y < B.Rect.Y; });
			for (const FRefText& H : Sorted)
			{
				TArray<FPersonalUICharacterInfoGroup>& To = H.Rect.X < 300.0 ? S.InfoLeft : S.InfoRight;
				FPersonalUICharacterInfoGroup G;
				G.Heading = H.Text;
				for (const FRefRow& R : Rows)
				{
					if (FMath::Abs(R.Rect.X - H.Rect.X) < 2.0 && HeadingAbove(R.Rect, 1e9) == H.Text)
					{
						G.Rows.Add({R.Label, R.Values.Num() ? R.Values[0] : FString()});
					}
				}
				To.Add(G);
			}
		}
		return S;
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
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICharacterPicturesTest, "ACE.Personal.UI.Character.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICharacterPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICharacterTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FCharFixture F(TEXT("Pictures"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIControls::SetListInPlaceForTests(true);
	const FString Out = PictureDir() / TEXT("Character");
	TSharedPtr<FJsonObject> Rects;
	{
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/character_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/character_rects.json) are not on this computer: pictures only."));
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
	// 2026-11-28: the spacing rule, per page and step (box's bottom and the bottom line, px from the page's top).
	TArray<FString> SpacingLines = {TEXT("Picture | step | box | bottom | line")};
	TArray<int32> SkillsListPx;
	Summary.Add(TEXT("Picture | step | worst rect (px, piece) | pixels outside text, icons, the scrollbar's handles and the XP to Raise bar's fill: mean, share > 24 | sizes"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	struct FShot
	{
		const TCHAR* Name;
		EPersonalUICharacterPage Page;
	};
	const FShot Shots[] = {
		{TEXT("Character_Attributes"), EPersonalUICharacterPage::Attributes},
		{TEXT("Character_Skills"), EPersonalUICharacterPage::Skills},
		{TEXT("Character_SkillsUntrained"), EPersonalUICharacterPage::Skills},
		{TEXT("Character_Titles"), EPersonalUICharacterPage::Titles},
		{TEXT("Character_Information"), EPersonalUICharacterPage::Information},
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
			FString Selected;
			FPersonalUICharacterSnapshot S = FromReference(Shot.Name, *Page100, Selected);
			PersonalUICharacter::SetSnapshotForTests(&S);
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUICharacter::ForgetClosedWindows();
			for (int32 N = 1; N <= 4; ++N)
			{
				PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
			}
			const FString Id = PersonalUIMenu::OpenNew(Section(), int32(Shot.Page), FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
			Render(Root, Screen);
			TSharedPtr<SPersonalUICharacterPage> P = PageOf(Id);
			if (!TestTrue(At + TEXT(": the page ") + Shot.Name, P.IsValid()))
			{
				continue;
			}
			if (Shot.Page == EPersonalUICharacterPage::Titles)
			{
				const int32 N = FCString::Atoi(*Selected);
				if (P->GetTitleRows().IsValidIndex(N - 1))
				{
					PersonalUICharacter::SetSelectedTitle(Id, P->GetTitleIds()[N - 1]);
				}
			}
			else if (!Selected.IsEmpty() && P->GetRow(Selected))
			{
				P->GetRow(Selected)->Click();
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
			if (PersonalUIWholePicture::At(Step))
			{
				// Interface Scale fixes: no palette rectangles at this step: the whole picture against its reference.
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Base);
				continue;
			}
			// At 80 and 120: the whole picture, with the XP to Raise bar at the reference's 62% (put in below), compared at the shot's end.
			FPicture Whole = Client;
			ON_SCOPE_EXIT
			{
				if (PersonalUIWholePicture::Compared(Step))
				{
					// The made-up icons, as the pixels at 100% leave them out below.
					TArray<FIntRect> MadeUp;
					for (const TArray<TSharedPtr<SPersonalUICharacterRow>>& List : {P->GetLeftRows(), P->GetListRows(), P->GetInsetRows()})
					{
						for (const TSharedPtr<SPersonalUICharacterRow>& Row : List)
						{
							if (Row->GetIconBox())
							{
								const FIntRect R = Of(Row->GetIconBox());
								MadeUp.Add(FIntRect(R.Min - FIntPoint(2, 2), R.Max + FIntPoint(2, 2)));
							}
						}
					}
					SavePng(Base + TEXT(".png"), Whole);
					PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Whole, Base, MadeUp);
				}
			};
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
			auto Check = [&](const FString& Piece, const FIntRect& C, const FRefRect& R)
			{
				const double Largest = FMath::Max(FMath::Max(FMath::Abs(C.Min.X - R.X), FMath::Abs(C.Min.Y - R.Y)), FMath::Max(FMath::Abs(C.Width() - R.W), FMath::Abs(C.Height() - R.H)));
				if (Largest > Worst)
				{
					Worst = Largest;
					WorstPiece = Piece;
				}
				const FString Text = FString::Printf(TEXT("%s: %s %s within 2 px (client %d,%d %dx%d, reference %.2f,%.2f %.2fx%.2f)"), *At, Shot.Name, *Piece,
					C.Min.X, C.Min.Y, C.Width(), C.Height(), R.X, R.Y, R.W, R.H);
				TestTrue(Text, Largest <= 2.0);
			};
			auto CheckRight = [&](const FString& Piece, int32 ClientRight, const FRefRect& R)
			{
				const double Diff = ClientRight - (R.X + R.W);
				const FString Text = FString::Printf(TEXT("%s: %s %s, the text's right end within 2 px (client %d, reference %.2f)"), *At, Shot.Name, *Piece, ClientRight, R.X + R.W);
				TestTrue(Text, FMath::Abs(Diff) <= 2.0);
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
			// 2026-11-28 (gvbz): the spacing rule. The content area is the page's body less 16 css px on all four sides; a box that
			// fills its column ends exactly on the bottom line (whole pixels: the body's foot less 16 css px rounded).
			const FIntRect PageRect = Of(PersonalUIMenu::FindWidget(Id)->GetPage());
			const FPersonalUIPageArea PageArea = FPersonalUIPageArea::ForBodyPx(PageRect.Size(), Step);
			const int32 LinePx = PageRect.Height() - Css(16.f, Step);
			auto OnLine = [&](const FString& What, const FIntRect& Box)
			{
				TestEqual(FString::Printf(TEXT("%s: %s: %s ends on the bottom line"), *At, Shot.Name, *What), Box.Max.Y - PageAt.Y, LinePx);
				SpacingLines.Add(FString::Printf(TEXT("%s | %d | %s | %d | %d"), Shot.Name, Step, *What, Box.Max.Y - PageAt.Y, LinePx));
			};
			if (Shot.Page == EPersonalUICharacterPage::Attributes || Shot.Page == EPersonalUICharacterPage::Skills)
			{
				// The columns 0.9 to 1.1 of the content area's width less the gap: 367.2 and 448.8 css px; the box at 16 + 367.2 + 24.
				const float LeftW = (PageArea.Width() - 24.f) * 0.45f, RightX = PageArea.Left() + LeftW + 24.f;
				const FIntRect Left = Of(P->GetLeftRows()[0]), Box = Of(P->GetScrollBox());
				Rule(TEXT("the left column's width"), Left.Width(), Css(16.f + LeftW, Step) - Css(16.f, Step));
				Rule(TEXT("the right column's left"), Box.Min.X - PageAt.X, Css(RightX, Step));
				Rule(TEXT("the right column's width"), Box.Width(), Css(PageArea.Right(), Step) - Css(RightX, Step));
				TestTrue(At + TEXT(": the columns 0.9 to 1.1"), FMath::Abs(Left.Width() * 1.1 - Box.Width() * 0.9) <= 2.0);
				if (Shot.Page == EPersonalUICharacterPage::Attributes)
				{
					// The list box is sized to its content: it ends after its last row, with no bar.
					TestFalse(At + TEXT(": Attributes: no bar"), P->GetScrollBox()->IsNeeded());
					Rule(TEXT("Attributes: the box ends after its last row"), Box.Max.Y, Of(P->GetListRows().Last()).Max.Y);
				}
				else
				{
					// Skills: the box under the list is 140 css px and ends on the bottom line; the list ends 14 above it, the same
					// for a trained and an untrained skill (the list never changes size with the selection).
					const FIntRect Inset = Of(P->GetInset());
					OnLine(TEXT("the box under the list"), Inset);
					Rule(TEXT("Skills: the box under the list is 140 css px"), Inset.Height(), Css(140.f, Step));
					Rule(TEXT("Skills: the list ends 14 above the box"), Inset.Min.Y - Box.Max.Y, Css(14.f, Step));
					Rule(TEXT("Skills: the list's height, whatever is selected"), Box.Height(), Css(PageArea.FillTo(16.f) - 154.f + 16.f, Step) - Css(16.f, Step));
					SkillsListPx.Add(Box.Height());
				}
			}
			else if (Shot.Page == EPersonalUICharacterPage::Titles)
			{
				OnLine(TEXT("the titles' list"), Of(P->GetScrollBox()));
				Rule(TEXT("Titles: the list's width"), Of(P->GetScrollBox()).Width(), Css(PageArea.Right() - 300.f - 24.f, Step) - Css(16.f, Step));
			}
			else
			{
				// Information: both boxes on the line (side by side, so they end together).
				OnLine(TEXT("the left box"), Of(P->GetScrollBox(0)));
				OnLine(TEXT("the right box"), Of(P->GetScrollBox(1)));
				Rule(TEXT("Information: the right box ends at the content area's right"), Of(P->GetScrollBox(1)).Max.X - PageAt.X, Css(PageArea.Right(), Step));
			}
			const TArray<FRefRect> Boxes = RefRects(Ref, TEXT("scroll_boxes")), Bars = RefRects(Ref, TEXT("scrollbars"));
			FIntRect View[2];
			for (int32 I = 0; I < Boxes.Num(); ++I)
			{
				if (TestTrue(At + TEXT(": scroll box ") + FString::FromInt(I), P->GetScrollBox(I).IsValid()))
				{
					View[I] = Of(P->GetScrollBox(I));
					Check(FString::Printf(TEXT("scroll_boxes %d"), I + 1), View[I], Boxes[I]);
					// Stage E1 1b: the bar only while there is something to scroll; the references draw it on every list (an example).
					if (Bars.IsValidIndex(I) && P->GetScrollBox(I)->IsNeeded())
					{
						Check(FString::Printf(TEXT("scrollbars %d"), I + 1), Of(P->GetScrollBox(I)->GetBar()), Bars[I]);
					}
					else if (Bars.IsValidIndex(I))
					{
						Reported.Add(FString::Printf(TEXT("%s: %s: scroll box %d fits, no bar (the reference's bar left out)"), *At, Shot.Name, I + 1));
					}
					BarShown.Add(FString::Printf(TEXT("%s %d: %s"), Shot.Name, I + 1, P->GetScrollBox(I)->IsNeeded() ? TEXT("bar") : TEXT("no bar")));
				}
			}
			auto InView = [&](const FIntRect& C) { return (View[0].Contains(C.Min) && View[0].Contains(C.Max - FIntPoint(1, 1))) || (View[1].Contains(C.Min) && View[1].Contains(C.Max - FIntPoint(1, 1))); };
			const TArray<FRefRect> Insets = RefRects(Ref, TEXT("insets"));
			if (Insets.Num())
			{
				Check(TEXT("insets"), Of(P->GetInset()), Insets[0]);
			}
			const TArray<FRefText> RefHeadings = RefTexts(Ref, TEXT("headings"), TEXT("text"));
			for (int32 I = 0; I < RefHeadings.Num() && I < P->GetHeadings().Num(); ++I)
			{
				const FIntRect C = Of(P->GetHeadings()[I]);
				if (Shot.Page == EPersonalUICharacterPage::Titles || InView(C))
				{
					Check(TEXT("heading ") + RefHeadings[I].Text, C, RefHeadings[I].Rect);
				}
			}
			// Rows: the left column's, the list's (those in view) and the box's, by label in order.
			TArray<TSharedPtr<SPersonalUICharacterRow>> Candidates;
			Candidates.Append(P->GetLeftRows());
			Candidates.Append(P->GetListRows());
			Candidates.Append(P->GetInsetRows());
			TSet<SPersonalUICharacterRow*> Used;
			for (const FRefRow& R : RefRows(Ref))
			{
				TSharedPtr<SPersonalUICharacterRow> Row;
				for (const TSharedPtr<SPersonalUICharacterRow>& Each : Candidates)
				{
					if (!Used.Contains(Each.Get()) && Each->GetLabelText() == R.Label)
					{
						Row = Each;
						Used.Add(Each.Get());
						break;
					}
				}
				if (!Row)
				{
					TestTrue(At + TEXT(": a row for ") + R.Label, false);
					continue;
				}
				const FIntRect C = Of(Row);
				const bool bList = P->GetListRows().Contains(Row);
				if (bList && !InView(C))
				{
					continue;
				}
				Check(TEXT("row ") + R.Label, C, R.Rect);
				if (R.bIcon && Row->GetIconBox())
				{
					Check(TEXT("icon ") + R.Label, Of(Row->GetIconBox()), R.Icon);
				}
				if (R.ValueRects.Num())
				{
					CheckRight(TEXT("value ") + R.Label, Of(Row->GetValueBox()).Max.X, R.ValueRects.Last());
				}
				if (R.ValueRects.Num() > 1 && Row->GetUnbuffedBox())
				{
					CheckRight(TEXT("unbuffed ") + R.Label, Of(Row->GetUnbuffedBox()).Max.X, R.ValueRects[0]);
				}
			}
			for (const FRefText& Meter : RefTexts(Ref, TEXT("meters"), TEXT("kind")))
			{
				const TSharedPtr<SPersonalUICharacterMeter> W = Meter.Text == TEXT("xp_to_next_level") ? P->GetLevelMeter() : P->GetRaiseMeter();
				if (TestTrue(At + TEXT(": the meter ") + Meter.Text, W.IsValid()))
				{
					Check(TEXT("meter ") + Meter.Text, Of(W), Meter.Rect);
				}
			}
			for (const FRefText& Arrow : RefTexts(Ref, TEXT("raise_arrows"), TEXT("label")))
			{
				const TSharedPtr<SPersonalUIRaise> W = Arrow.Text == TEXT("Raise by 10") ? P->GetRaiseTen() : Arrow.Text == TEXT("Raise by 1") ? P->GetRaiseOne() : P->GetTrain();
				if (TestTrue(At + TEXT(": the arrow ") + Arrow.Text, W.IsValid()))
				{
					Check(TEXT("arrow ") + Arrow.Text, Of(W), Arrow.Rect);
				}
			}
			const TArray<FRefRect> Rules = RefRects(Ref, TEXT("rules"));
			if (Rules.Num())
			{
				Check(TEXT("rule"), Of(P->GetRule()), Rules[0]);
			}
			const TArray<FRefText> ListRows = RefTexts(Ref, TEXT("list_rows"), TEXT("text"));
			for (int32 I = 0; I < ListRows.Num() && I < P->GetTitleRows().Num(); ++I)
			{
				const FIntRect C = Of(P->GetTitleRows()[I]);
				if (InView(C))
				{
					// The card draws the bar to show its place; where the client hides it (the list fits), the row runs to the box's edge.
					FRefRect R = ListRows[I].Rect;
					if (!P->GetScrollBox()->IsNeeded() && Bars.Num())
					{
						R.W = Bars[0].X + Bars[0].W - R.X;
					}
					Check(TEXT("title row ") + ListRows[I].Text, C, R);
				}
			}
			const TArray<FRefText> Buttons = RefTexts(Ref, TEXT("buttons"), TEXT("text"));
			if (Buttons.Num())
			{
				Check(TEXT("button"), Of(P->GetSetButton()), Buttons[0].Rect);
			}

			// Pixels: text, icons, the scrollbars' handles and the XP to Raise bar's fill left out (examples, or drawn by another font
			// engine), as the stage D pictures.
			TArray<FIntRect> Skip;
			auto SkipWidget = [&](const TSharedPtr<SWidget>& W, int32 Grow) { if (W) { const FIntRect R = Of(W); Skip.Add(FIntRect(R.Min - FIntPoint(Grow, Grow), R.Max + FIntPoint(Grow, Grow))); } };
			auto SkipRef = [&](const FRefRect& R, int32 Grow) { Skip.Add(FIntRect(FMath::FloorToInt(R.X) - Grow, FMath::FloorToInt(R.Y) - Grow, FMath::CeilToInt(R.X + R.W) + Grow, FMath::CeilToInt(R.Y + R.H) + Grow)); };
			for (const TSharedPtr<SPersonalUICharacterRow>& Row : Candidates)
			{
				SkipWidget(Row->GetLabelBox(), 3);
				SkipWidget(Row->GetValueBox(), 3);
				SkipWidget(Row->GetUnbuffedBox(), 3);
				SkipWidget(Row->GetIconBox(), 2);
			}
			for (const FRefRow& R : RefRows(Ref))
			{
				for (const FRefRect& V : R.ValueRects)
				{
					SkipRef(V, 3);
				}
				if (R.bIcon)
				{
					SkipRef(R.Icon, 2);
				}
				// The reference's label: from the row's text start.
				SkipRef(FRefRect{R.Rect.X + (R.bIcon ? R.Icon.W + Css(10.f, Step) : 0.0), R.Rect.Y + 1, Css(260.f, Step) * 1.0, R.Rect.H - 2}, 1);
			}
			for (int32 I = 0; I < P->GetHeadings().Num(); ++I)
			{
				const FIntRect H = Of(P->GetHeadings()[I]);
				Skip.Add(FIntRect(H.Min - FIntPoint(2, 3), FIntPoint(H.Min.X + Css(24.f, Step) + PersonalUIFonts::WidthPx(P->GetHeadingTexts()[I].RightChop(P->GetHeadingTexts()[I].Find(TEXT("|")) + 1), PersonalUIFonts::Section(), Step) + 6, H.Max.Y + 3)));
			}
			for (const FRefText& T : RefTexts(Ref, TEXT("other_text"), TEXT("text")))
			{
				SkipRef(T.Rect, 4);
			}
			for (const TSharedPtr<SWidget>& W : {P->GetNameBox(), P->GetLine2Box(), P->GetLine3Box(), P->GetLevelBox(), P->GetInsetTitle(), P->GetCurrentTitleBox()})
			{
				SkipWidget(W, 4);
			}
			for (const TSharedPtr<SPersonalUICharacterMeter>& W : {P->GetLevelMeter(), P->GetRaiseMeter()})
			{
				if (W)
				{
					SkipWidget(W->GetLeftBox(), 3);
					SkipWidget(W->GetRightBox(), 3);
				}
			}
			if (P->GetRaiseMeter())
			{
				// The reference's bar is at 62% (an example); the client's is full here (the arrows are available). Its fill is
				// compared on its own below.
				const FIntRect R = Of(P->GetRaiseMeter());
				Skip.Add(FIntRect(R.Min + FIntPoint(Css(2.f, Step), Css(2.f, Step)), R.Max - FIntPoint(Css(2.f, Step), Css(2.f, Step))));
			}
			if (P->GetRaiseTen())
			{
				const FIntRect R = Of(P->GetRaiseTen());
				Skip.Add(FIntRect(R.Min.X - Css(7.f, Step), R.Min.Y + Css(8.f, Step), R.Max.X + Css(7.f, Step), R.Max.Y));
			}
			for (const TSharedPtr<SPersonalUIListRow>& Row : P->GetTitleRows())
			{
				const FIntRect R = Of(Row);
				Skip.Add(FIntRect(R.Min.X + Css(4.f, Step), R.Min.Y + Css(4.f, Step), R.Min.X + Css(240.f, Step), R.Max.Y - Css(3.f, Step)));
			}
			if (P->GetSetButton())
			{
				const FIntRect R = Of(P->GetSetButton());
				Skip.Add(FIntRect(R.Min + FIntPoint(Css(10.f, Step), Css(4.f, Step)), R.Max - FIntPoint(Css(10.f, Step), Css(4.f, Step))));
			}
			for (int32 I = 0; I < 2; ++I)
			{
				if (P->GetScrollBox(I) && P->GetScrollBox(I)->IsNeeded())
				{
					const FIntRect Bar = Of(P->GetScrollBox(I)->GetBar());
					const int32 Cap = PersonalUISizes::Px(PersonalUISizes::ESize::ScrollArrow, Step);
					Skip.Add(FIntRect(Bar.Min.X, Bar.Min.Y + Cap, Bar.Max.X, Bar.Max.Y - Cap));
				}
				else if (P->GetScrollBox(I) && Bars.IsValidIndex(I))
				{
					// The list fits: the reference's bar (an example) and the box's line beside it are left out.
					SkipRef(FRefRect{Bars[I].X - Css(2.f, Step), Bars[I].Y, Bars[I].W + Css(2.f, Step), Bars[I].H}, 1);
				}
			}
			if (const TSharedPtr<SPersonalUITabs> Tabs = PersonalUIMenu::FindWidget(Id)->GetSectionTabs())
			{
				const int32 In = Css(4.f, Step);
				for (const TSharedPtr<SPersonalUITab>& Tab : Tabs->GetTabs())
				{
					const FIntRect T = Of(Tab);
					Skip.Add(FIntRect(T.Min.X + In - 2, T.Min.Y + In - 2, T.Max.X - In + 2, T.Max.Y + 2));
				}
			}
			if (const TSharedPtr<SPersonalUITabs> Tabs = PersonalUIMenu::FindWidget(Id)->GetPageTabs())
			{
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

			// The XP to Raise bar at the reference's 62%: its fill against the reference's, outside its text.
			if (P->GetRaiseMeter() && Shot.Page != EPersonalUICharacterPage::Titles)
			{
				FPersonalUICharacterSnapshot Part = S;
				if (const FPersonalUICharacterStat* Sel = Part.FindStat(P->GetSelectedKey()))
				{
					for (TArray<FPersonalUICharacterStat>* List : {&Part.Attributes, &Part.Vitals, &Part.Skills})
					{
						for (FPersonalUICharacterStat& Each : *List)
						{
							if (Each.Key() == Sel->Key())
							{
								Each.NextCost = 1000;
							}
						}
					}
					Part.Unassigned = 620;
					PersonalUICharacter::SetSnapshotForTests(&Part);
					Render(Root, Screen);
					const FPicture Shot62 = Crop(Render(Root, Screen), FIntRect(Origin, WindowRect.Max + FIntPoint(M, M)));
					const FIntRect R = Of(P->GetRaiseMeter());
					const FIntRect L = Of(P->GetRaiseMeter()->GetLeftBox()), Rt = Of(P->GetRaiseMeter()->GetRightBox());
					double MSum = 0;
					int64 MCount = 0, MOver = 0;
					for (int32 Y = R.Min.Y; Y < R.Max.Y; ++Y)
					{
						for (int32 X = R.Min.X; X < R.Max.X; ++X)
						{
							const FIntPoint Pt(X, Y);
							if (FIntRect(L.Min - FIntPoint(3, 3), L.Max + FIntPoint(3, 3)).Contains(Pt) || FIntRect(Rt.Min - FIntPoint(Css(40.f, Step), 3), Rt.Max + FIntPoint(3, 3)).Contains(Pt))
							{
								continue;
							}
							const FColor A = Shot62.At(X, Y), B = Reference.At(X, Y);
							const int32 DR = FMath::Abs(A.R - B.R), DG = FMath::Abs(A.G - B.G), DB = FMath::Abs(A.B - B.B);
							MSum += (DR + DG + DB) / 3.0;
							++MCount;
							MOver += FMath::Max3(DR, DG, DB) > 24 ? 1 : 0;
						}
					}
					const double MMean = MCount ? MSum / MCount : 0.0, MShare = MCount ? double(MOver) / MCount : 0.0;
					Summary.Add(FString::Printf(TEXT("%s XP to Raise at 62%% | %d | fill ends at %d (meter %d-%d) | %.2f, %.2f%%"), Shot.Name, Step, R.Min.X + P->GetRaiseMeter()->FillEndPx(R.Width()), R.Min.X, R.Max.X, MMean, MShare * 100.0));
					SavePng(Base + TEXT("_raise62.png"), Crop(Shot62, R));
					for (int32 Y = R.Min.Y; Y < R.Max.Y; ++Y)
					{
						for (int32 X = R.Min.X; X < R.Max.X; ++X)
						{
							Whole.Pixels[Y * Whole.W + X] = Shot62.At(X, Y);
						}
					}
					TestTrue(FString::Printf(TEXT("%s: %s: the XP to Raise bar at 62%% matches (mean %.2f, share > 24 %.2f%%)"), *At, Shot.Name, MMean, MShare * 100.0), MMean <= 3.0 && MShare <= 0.03);
					TestFalse(At + TEXT(": at 62% the arrows are not available"), P->GetRaiseOne()->IsAvailable());
					PersonalUICharacter::SetSnapshotForTests(&S);
				}
			}
		}

		// Text centering (the theme's rule: single-line text on its capitals, within 0.6 px; centered text on the column).
		{
			FPersonalUICharacterSnapshot Caps = MakeSnapshot();
			Caps.Name = TEXT("HHHH");
			Caps.Gender = TEXT("HHHH");
			Caps.Heritage.Reset();
			Caps.Title.Reset();
			Caps.PkStatus = TEXT("HHHH");
			SPersonalUICharacterPage::SetLevelTextForTests(TEXT("HHH"));
			ON_SCOPE_EXIT { SPersonalUICharacterPage::SetLevelTextForTests(FString()); };
			PersonalUICharacter::SetSnapshotForTests(&Caps);
			PersonalUIMenu::CloseAll(TEXT("test"));
			const FString Id = PersonalUIMenu::OpenNew(Section(), int32(EPersonalUICharacterPage::Attributes), FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
			Render(Root, Screen);
			const FPicture Pic = Render(Root, Screen);
			const TSharedPtr<SPersonalUICharacterPage> P = PageOf(Id);
			struct FBox { const TCHAR* Name; TSharedPtr<SWidget> W; };
			for (const FBox& B : {FBox{TEXT("the name"), P->GetNameBox()}, FBox{TEXT("gender, heritage and title"), P->GetLine2Box()}, FBox{TEXT("player killer status"), P->GetLine3Box()},
				FBox{TEXT("the level"), P->GetLevelBox()}})
			{
				const FIntRect R = RectOf(B.W);
				const FCaps C = MeasureCaps(Pic, R);
				const FIntPoint Ink = InkColumns(Pic, R);
				const double OffY = C.Middle() - (R.Min.Y + R.Height() / 2.0), OffX = (Ink.X + Ink.Y + 1) / 2.0 - (R.Min.X + R.Width() / 2.0);
				TestTrue(FString::Printf(TEXT("%s: %s on its capitals (off %+.2f px)"), *At, B.Name, OffY), C.bFound && FMath::Abs(OffY) <= 0.6);
				TestTrue(FString::Printf(TEXT("%s: %s centered on the column (off %+.2f px)"), *At, B.Name, OffX), FMath::Abs(OffX) <= 1.0);
				Centering.Add(FString::Printf(TEXT("%s | %d | capitals off %+.2f px | across off %+.2f px"), B.Name, Step, OffY, OffX));
			}
		}
		{
			// The meters' text: the percentage, XP to Raise and the cost, on their capitals in the bar's inside.
			for (const bool bRaise : {false, true})
			{
				TSharedRef<SPersonalUICharacterMeter> W = SNew(SPersonalUICharacterMeter).bRaise(bRaise).Share(0.5f).LeftText(FText::FromString(TEXT("HHHH"))).RightText(FText::FromString(TEXT("HHHH")));
				const FIntPoint Size = bRaise ? FIntPoint(Css(430.f, Step), Css(30.f, Step)) : FIntPoint(Css(276.f, Step), Css(24.f, Step));
				const FIntPoint Canvas = Size + FIntPoint(2 * M, 2 * M);
				const TSharedRef<SWidget> Root2 = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
					+ SOverlay::Slot().Padding(float(M), float(M), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)
					[SNew(SPersonalUIScaler)[SNew(SBox).WidthOverride(PersonalUIScale::Units(Size.X)).HeightOverride(PersonalUIScale::Units(Size.Y))[W]]];
				Render(Root2, Canvas);
				const FPicture Pic = Render(Root2, Canvas);
				const int32 Border = Css(2.f, Step);
				const double Middle = M + Border + (Size.Y - 2 * Border) / 2.0;
				const FCaps Left = MeasureCaps(Pic, FIntRect(M, M + Border, M + Size.X / 2, M + Size.Y - Border));
				TestTrue(FString::Printf(TEXT("%s: %s's left text on its capitals (off %+.2f px)"), *At, bRaise ? TEXT("XP to Raise") : TEXT("the gold bar"), Left.Middle() - Middle), Left.bFound && FMath::Abs(Left.Middle() - Middle) <= 0.6);
				Centering.Add(FString::Printf(TEXT("%s left text | %d | capitals off %+.2f px"), bRaise ? TEXT("XP to Raise") : TEXT("Gold bar"), Step, Left.Middle() - Middle));
				if (bRaise)
				{
					const FCaps Right = MeasureCaps(Pic, FIntRect(M + Size.X / 2, M + Border, M + Size.X, M + Size.Y - Border));
					TestTrue(FString::Printf(TEXT("%s: XP to Raise's cost on its capitals (off %+.2f px)"), *At, Right.Middle() - Middle), Right.bFound && FMath::Abs(Right.Middle() - Middle) <= 0.6);
					Centering.Add(FString::Printf(TEXT("XP to Raise cost | %d | capitals off %+.2f px"), Step, Right.Middle() - Middle));
				}
			}
			// The +10 label on its arrow: centered across, its capitals on the label's box. The label alone: the pixels where the
			// arrow with the label differs from the plain arrow, on black.
			{
				const FIntPoint Size(Css(30.f, Step), Css(26.f, Step));
				const FIntPoint Canvas = Size + FIntPoint(2 * M, 2 * M);
				auto Shoot = [&](bool bTen, TSharedPtr<SPersonalUIRaise>& OutW)
				{
					SAssignNew(OutW, SPersonalUIRaise).bTen(bTen);
					const TSharedRef<SWidget> Root2 = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
						+ SOverlay::Slot().Padding(float(M), float(M), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)
						[SNew(SPersonalUIScaler)[SNew(SBox).WidthOverride(PersonalUIScale::Units(Size.X)).HeightOverride(PersonalUIScale::Units(Size.Y))[OutW.ToSharedRef()]]];
					Render(Root2, Canvas);
					return Render(Root2, Canvas);
				};
				TSharedPtr<SPersonalUIRaise> W, Plain;
				const FPicture Ten = Shoot(true, W), Without = Shoot(false, Plain);
				SavePng(Out / FString::Printf(TEXT("%d/Raise10.png"), Step), Ten);
				// Stage E1 1b: the label is every pixel it changes (its fill and its black outline), as a grey of how much it changes it,
				// so the thin arm of the + counts as much as the rest (its brightness alone fell under the measure at 80 and 100%).
				// Across: every pixel the label changes; up and down: its light fill alone (the capitals' measure).
				FPicture Pic = Ten, Fill = Ten;
				for (int32 I = 0; I < Pic.Pixels.Num(); ++I)
				{
					const FColor A = Ten.Pixels[I], B = Without.Pixels[I];
					const int32 Change = FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B));
					const uint8 G = uint8(Change < 8 ? 0 : FMath::Min(255, Change * 2));
					Pic.Pixels[I] = FColor(G, G, G, 255);
					if (Change < 8)
					{
						Fill.Pixels[I] = FColor::Black;
					}
				}
				SavePng(Out / FString::Printf(TEXT("%d/Raise10_label.png"), Step), Pic);
				const FIntRect Label = W->LabelRectPx();
				const FIntRect Area(M + Label.Min.X - Css(4.f, Step), M + Label.Min.Y - Css(3.f, Step), M + Label.Max.X + Css(4.f, Step), M + Label.Max.Y + Css(3.f, Step));
				const FIntPoint Ink = InkColumns(Pic, Area, 90.f);
				const double OffX = (Ink.X + Ink.Y + 1) / 2.0 - (M + Size.X / 2.0);
				const FCaps C = MeasureCaps(Fill, Area);
				// The label is figures, which are shorter than the capitals: its baseline (the figures stand on it) is where the
				// capitals' rule puts it (the box's middle plus half the cap height).
				PersonalUIFonts::FSpec TenSpec;
				TenSpec.bBold = true;
				TenSpec.Css = 13.f;
				TenSpec.LineCss = 13.f;
				FSlateFontInfo TenFont = PersonalUIFonts::Font(TenSpec);
				TenFont.OutlineSettings.OutlineSize = 1;
				const double Baseline = M + PersonalUITextCenter::BaselinePx(float(Label.Min.Y), float(Label.Height()), TenFont, Step);
				const double OffY = C.Middle() - (M + Label.Min.Y + Label.Height() / 2.0), OffBase = C.Bottom - Baseline;
				TestTrue(FString::Printf(TEXT("%s: +10 centered on the arrow within half a pixel (off %+.2f px)"), *At, OffX), FMath::Abs(OffX) <= 0.5);
				TestTrue(FString::Printf(TEXT("%s: +10 centered on its box (the drawn figures' middle off %+.2f px; baseline %+.2f px)"), *At, OffY, OffBase), C.bFound && FMath::Abs(OffY) <= 0.6);
				Centering.Add(FString::Printf(TEXT("+10 label | %d | across off %+.2f px | baseline off %+.2f px | figures' middle off %+.2f px"), Step, OffX, OffBase, OffY));
			}
			// The button's text.
			{
				TSharedRef<SPersonalUIButton> W = SNew(SPersonalUIButton).Text(FText::FromString(TEXT("HHHH")));
				const FIntPoint Size(Css(276.f, Step), Css(32.f, Step));
				const FIntPoint Canvas = Size + FIntPoint(2 * M, 2 * M);
				const TSharedRef<SWidget> Root2 = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
					+ SOverlay::Slot().Padding(float(M), float(M), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)
					[SNew(SPersonalUIScaler)[SNew(SBox).WidthOverride(PersonalUIScale::Units(Size.X)).HeightOverride(PersonalUIScale::Units(Size.Y))[W]]];
				Render(Root2, Canvas);
				const FPicture Pic = Render(Root2, Canvas);
				const PersonalUIFrame::FSpan Inside = SPersonalUIButton::InsidePx(EPersonalUIButtonColor::Red, false, Step);
				const FCaps C = MeasureCaps(Pic, FIntRect(M + Css(10.f, Step), M + Inside.Top, M + Size.X - Css(10.f, Step), M + Inside.Bottom));
				const double OffY = C.Middle() - (M + (Inside.Top + Inside.Bottom) / 2.0);
				const FIntPoint Ink = InkColumns(Pic, FIntRect(M + Css(10.f, Step), M + Inside.Top, M + Size.X - Css(10.f, Step), M + Inside.Bottom));
				const double OffX = (Ink.X + Ink.Y + 1) / 2.0 - (M + Size.X / 2.0);
				TestTrue(FString::Printf(TEXT("%s: Set as Display Title's text on its capitals (off %+.2f px)"), *At, OffY), C.bFound && FMath::Abs(OffY) <= 0.6);
				TestTrue(FString::Printf(TEXT("%s: and centered across (off %+.2f px)"), *At, OffX), FMath::Abs(OffX) <= 1.0);
				Centering.Add(FString::Printf(TEXT("Button text | %d | capitals off %+.2f px | across off %+.2f px"), Step, OffY, OffX));
			}
		}
	}
	TArray<FString> All = Summary;
	All.Add(TEXT(""));
	All.Append(Centering);
	All.Add(TEXT(""));
	All.Add(TEXT("Bars (stage E1 1b: only while there is something to scroll):"));
	All.Append(BarShown);
	All.Add(TEXT(""));
	All.Add(TEXT("Places more than 2 px off at the other steps, and bars left out (reported):"));
	All.Append(Reported);
	All.Add(TEXT(""));
	All.Add(TEXT("The spacing rule (2026-11-28): filling boxes on the bottom line"));
	All.Append(SpacingLines);
	// Skills, trained and untrained at each step: the list the same height.
	for (int32 I = 0; I + 1 < SkillsListPx.Num(); I += 2)
	{
		TestEqual(FString::Printf(TEXT("Skills: the list as high for a trained and an untrained skill (pair %d)"), I / 2 + 1), SkillsListPx[I + 1], SkillsListPx[I]);
	}
	FFileHelper::SaveStringArrayToFile(All, *(Out / TEXT("Summary.txt")));
	return true;
}

// After-merge build 1, step 9 (P8): the Skills page's rows and box look nothing up on a frame with no change. A frame is every bound value
// read once (each row's label, value and selected look; the box's title and arrows), as Slate reads them when it paints. A new selection
// or new numbers are looked up once, then nothing again.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICharacterNoLookupTest, "ACE.Personal.UI.Character.SkillsNoLookupPerFrame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICharacterNoLookupTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICharacterTests;
	FCharFixture F(TEXT("NoLookup"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUICharacterSnapshot S = MakeSnapshot();
	PersonalUICharacter::SetSnapshotForTests(&S);
	const FString Id = Open(EPersonalUICharacterPage::Skills);
	const TSharedPtr<SPersonalUICharacterPage> P = PageOf(Id);
	if (!TestTrue(TEXT("the Skills page"), P.IsValid() && P->GetPage() == EPersonalUICharacterPage::Skills && P->GetListRows().Num() > 2))
	{
		return false;
	}
	auto Frame = [&P]
	{
		FString All;
		for (const TSharedPtr<SPersonalUICharacterRow>& Row : P->GetListRows())
		{
			All += Row->GetLabelText() + Row->GetValueText() + (Row->IsSelected() ? TEXT("*") : TEXT(""));
		}
		for (const TSharedPtr<SPersonalUIRaise>& Arrow : {P->GetRaiseTen(), P->GetRaiseOne(), P->GetTrain()})
		{
			All += Arrow && Arrow->IsAvailable() ? TEXT("+") : TEXT("-");
		}
		All += P->GetSelectedKey();
		return All;
	};
	const FString First = Frame();
	const uint64 Before = FPersonalUICharacterSnapshot::FindStatCalls();
	for (int32 N = 0; N < 5; ++N)
	{
		TestEqual(TEXT("a frame with no change shows the same"), Frame(), First);
	}
	TestEqual(TEXT("five frames with no change: no lookup"), FPersonalUICharacterSnapshot::FindStatCalls(), Before);
	// Another row selected: looked up once, then not again.
	const FString Other = P->GetRowKeys().Last();
	PersonalUICharacter::SetSelectedKey(Id, EPersonalUICharacterPage::Skills, Other);
	Frame();
	const uint64 AfterSelect = FPersonalUICharacterSnapshot::FindStatCalls();
	TestTrue(TEXT("a new selection: looked up once"), AfterSelect > Before && AfterSelect - Before <= 2);
	TestEqual(TEXT("the new selection shows"), P->GetSelectedKey(), Other);
	TestTrue(TEXT("its row has the selected look"), P->GetRow(Other)->IsSelected() && !P->GetListRows()[0]->IsSelected());
	Frame();
	Frame();
	TestEqual(TEXT("then no lookup"), FPersonalUICharacterSnapshot::FindStatCalls(), AfterSelect);
	// New numbers: the rows' texts once, then no lookup; the row shows the new value.
	FPersonalUICharacterSnapshot Later = S;
	const FString Key = P->GetRowKeys()[1];
	FPersonalUICharacterStat* Changed = nullptr;
	for (FPersonalUICharacterStat& Each : Later.Skills)
	{
		if (Each.Key() == Key)
		{
			Changed = &Each;
		}
	}
	if (TestNotNull(TEXT("a skill row"), Changed))
	{
		Changed->Buffed += 1;
		PersonalUICharacter::SetSnapshotForTests(&Later);
		Frame();
		const uint64 AfterNumbers = FPersonalUICharacterSnapshot::FindStatCalls();
		TestEqual(TEXT("new numbers: the row's new value"), P->GetRow(Key)->GetValueText(), PersonalUICharacterModel::Number(Changed->Buffed));
		Frame();
		Frame();
		TestEqual(TEXT("new numbers: then no lookup"), FPersonalUICharacterSnapshot::FindStatCalls(), AfterNumbers);
	}
	return true;
}

// Fixes after build 1, step 4: the Skills box (under the list) formats its texts once per change of the selection or the numbers, not on
// every frame. A frame is every bound value of the box read once, as Slate reads them when it paints.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICharacterBoxNoFormatTest, "ACE.Personal.UI.Character.SkillsBoxNoFormatPerFrame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICharacterBoxNoFormatTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICharacterTests;
	FCharFixture F(TEXT("BoxNoFormat"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUICharacterSnapshot S = MakeSnapshot();
	PersonalUICharacter::SetSnapshotForTests(&S);
	const FString Id = Open(EPersonalUICharacterPage::Skills);
	const TSharedPtr<SPersonalUICharacterPage> P = PageOf(Id);
	if (!TestTrue(TEXT("the Skills page and its box"), P.IsValid() && P->GetPage() == EPersonalUICharacterPage::Skills && P->GetInsetRows().Num() > 0))
	{
		return false;
	}
	auto Frame = [&P]
	{
		FString All;
		for (const TSharedPtr<SPersonalUICharacterRow>& Row : P->GetInsetRows())
		{
			All += Row->GetValueText() + TEXT("|");
		}
		for (const TSharedPtr<SPersonalUIRaise>& Arrow : {P->GetRaiseTen(), P->GetRaiseOne(), P->GetTrain()})
		{
			All += Arrow && Arrow->IsAvailable() ? TEXT("+") : TEXT("-");
		}
		return All;
	};
	const FString First = Frame();
	const int32 Before = P->GetInsetUpdates();
	for (int32 N = 0; N < 5; ++N)
	{
		TestEqual(TEXT("a frame with no change shows the same"), Frame(), First);
	}
	TestEqual(TEXT("five frames with no change: the box's texts not formatted again"), P->GetInsetUpdates(), Before);
	// New numbers: once, and the box shows them.
	FPersonalUICharacterSnapshot Later = S;
	Later.Unassigned += 1000;
	Later.SkillCredits += 1;
	PersonalUICharacter::SetSnapshotForTests(&Later);
	Frame();
	const int32 AfterNumbers = P->GetInsetUpdates();
	TestEqual(TEXT("new numbers: worked out once"), AfterNumbers, Before + 1);
	const FString Credits = PersonalUICharacterModel::Number(Later.SkillCredits);
	TestTrue(TEXT("new numbers: the box shows the new credits"), P->GetInsetRows().ContainsByPredicate([&Credits](const TSharedPtr<SPersonalUICharacterRow>& Row) { return Row->GetValueText() == Credits; }));
	Frame();
	Frame();
	TestEqual(TEXT("then not again"), P->GetInsetUpdates(), AfterNumbers);
	// Another row selected: once.
	PersonalUICharacter::SetSelectedKey(Id, EPersonalUICharacterPage::Skills, P->GetRowKeys().Last());
	Frame();
	TestEqual(TEXT("a new selection: worked out once"), P->GetInsetUpdates(), AfterNumbers + 1);
	Frame();
	TestEqual(TEXT("then not again"), P->GetInsetUpdates(), AfterNumbers + 1);
	return true;
}

#endif

// After-merge build 2, step 7 (gvbz, 2026-12-02): the left column (name, the two lines, the level, Luminance, Total XP, XP to Next Level)
// and the level bar's text are worked out once per snapshot shown, not on every frame. A frame is every bound value read once, as Slate
// reads them when it paints.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICharacterLeftNoFormatTest, "ACE.Personal.UI.Character.LeftColumnNoFormatPerFrame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICharacterLeftNoFormatTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICharacterTests;
	FCharFixture F(TEXT("LeftNoFormat"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUICharacterSnapshot S = MakeSnapshot();
	PersonalUICharacter::SetSnapshotForTests(&S);
	const FString Id = Open(EPersonalUICharacterPage::Attributes);
	const TSharedPtr<SPersonalUICharacterPage> P = PageOf(Id);
	if (!TestTrue(TEXT("the Attributes page and its left column"), P.IsValid() && P->GetLeftRows().Num() == 3 && P->GetLevelMeter().IsValid()))
	{
		return false;
	}
	auto Frame = [&P]
	{
		FString All;
		for (const TSharedPtr<SPersonalUICharacterRow>& Row : P->GetLeftRows())
		{
			All += Row->GetValueText() + TEXT("|");
		}
		return All;
	};
	const FString First = Frame();
	const int32 Before = P->GetLeftUpdates();
	for (int32 N = 0; N < 5; ++N)
	{
		TestEqual(TEXT("a frame with no change shows the same"), Frame(), First);
	}
	TestEqual(TEXT("five frames with no change: the left column's texts not formatted again"), P->GetLeftUpdates(), Before);
	FPersonalUICharacterSnapshot Later = S;
	Later.TotalXp += 5000;
	PersonalUICharacter::SetSnapshotForTests(&Later);
	Frame();
	TestEqual(TEXT("new numbers: worked out once"), P->GetLeftUpdates(), Before + 1);
	TestTrue(TEXT("new numbers: Total XP shows them"), P->GetLeftRows()[1]->GetValueText() == PersonalUICharacterModel::Number(Later.TotalXp));
	Frame();
	Frame();
	TestEqual(TEXT("then not again"), P->GetLeftUpdates(), Before + 1);
	return true;
}
