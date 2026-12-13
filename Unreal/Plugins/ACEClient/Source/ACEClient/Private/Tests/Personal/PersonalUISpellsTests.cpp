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
#include "Widgets/SOverlay.h"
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
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUISpellsModel.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUISpellsPage.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, stage E2: the Spells section's tests. The picture helpers are copies of the stage D and E1 ones
 * (PersonalUICharacterTests.cpp), in this file's own namespace.
 */
namespace PersonalUISpellsTests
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

	// --- A made-up character -----------------------------------------------------------------------------------------------

	struct FMadeUpSpell
	{
		int32 Id;
		const TCHAR* Name;
		int32 School;
		int32 Level;
		uint32 Order;
	};

	/** Spells out of order in the client's list; two share a DisplayOrder (then the id decides); one has no school or level. */
	const TArray<FMadeUpSpell>& MadeUpSpells()
	{
		static const TArray<FMadeUpSpell> Spells = {
			{13, TEXT("War Spell Seven"), 1, 7, 10},
			{10, TEXT("Creature Spell One"), 4, 1, 50},
			{15, TEXT("Spell Without a School"), 0, 0, 60},
			{12, TEXT("Life Spell Seven"), 2, 7, 10},
			{11, TEXT("Item Spell Two"), 3, 2, 20},
			{14, TEXT("Void Spell Eight"), 5, 8, 5},
		};
		return Spells;
	}

	FACEWorldObject Item(int32 Wcid, int32 Stack)
	{
		FACEWorldObject O;
		O.WeenieClassId = Wcid;
		O.StackSize = Stack;
		return O;
	}

	PersonalUISpellsModel::FSource MakeSource()
	{
		PersonalUISpellsModel::FSource Src;
		// The server's list (with one id twice and one the DAT does not know).
		Src.Known = {13, 10, 15, 12, 11, 14, 12, 99};
		Src.Filters = 0x3FFFu;
		Src.SpellInfo = [](int32 Id, FString& Name, int32& School, int32& Level, uint32& Order)
		{
			for (const FMadeUpSpell& S : MadeUpSpells())
			{
				if (S.Id == Id)
				{
					Name = S.Name;
					School = S.School;
					Level = S.Level;
					Order = S.Order;
					return true;
				}
			}
			return false;
		};
		// The DAT's table by type, then name (as GetSpellComponents sorts it): every scarab, Chorizite, an herb, Prismatic Taper.
		Src.Components = {{693, TEXT("Chorizite"), 1, 0x06001A0C}, {691, TEXT("Copper Scarab"), 1, 0x06001A01}, {7300, TEXT("Dark Scarab"), 1, 0x06001A0B},
			{689, TEXT("Diamond Scarab"), 1, 0x06001A02}, {687, TEXT("Gold Scarab"), 1, 0x06001A05}, {688, TEXT("Iron Scarab"), 1, 0x06001A06},
			{686, TEXT("Lead Scarab"), 1, 0x06001A07}, {37155, TEXT("Mana Scarab"), 1, 0x06001A08}, {8897, TEXT("Platinum Scarab"), 1, 0x06001A09},
			{692, TEXT("Pyreal Scarab"), 1, 0x06001A0A}, {690, TEXT("Silver Scarab"), 1, 0x06001A0D}, {7299, TEXT("Hyssop"), 2, 0x06001A03},
			{1650, TEXT("Prismatic Taper"), 6, 0x06001A04}};
		// Held over two packs: a stack in each, a stack size 0 (counts 1), an item that is no component, and components the page does
		// not list (Dark Scarab, Hyssop).
		PersonalUISpellsModel::AddCarried(Src.Carried, {Item(691, 30), Item(1650, 100), Item(12345, 5), Item(7300, 4)});
		PersonalUISpellsModel::AddCarried(Src.Carried, {Item(691, 15), Item(689, 0), Item(7299, 9)});
		Src.Desired = {{691, 25}};
		return Src;
	}

	FPersonalUISpellsSnapshot MakeSnapshot()
	{
		FPersonalUISpellsSnapshot S;
		PersonalUISpellsModel::Read(MakeSource(), S);
		return S;
	}

	/** The client's spell examination text for the made-up Life spell (TryGetSpellExamination's lines). */
	FString LifeExamination()
	{
		return TEXT("Life Magic\nDifficulty: 325\nBase mana: 70\nRange: 5.0 m + 0.250 m per skill point\nBase duration: 240 seconds\n\n")
			TEXT("Increases damage the target takes from acid by 185%.\n\nIngredients: Platinum Scarab, Prismatic Taper (4)");
	}

	/** Everything the pages and actions do with the world, never the client. */
	struct FSpellsFixture
	{
		PersonalUISpells::FEnv Env;
		TArray<FString> Chat;
		TArray<FString> Notices;
		TArray<uint32> Filters;
		TArray<int32> Removed;
		TArray<TPair<int32, int32>> Kept;
		TArray<FPersonalUIConfirmForm> Asked;
		TFunction<void(const FString&)> Answer;
		TArray<int32> Deck;
		bool bDeckOn = true;
		bool bFourth = false;
		/** The Action Deck's grid on screen (12 columns by 3 or 4 rows of 40 px), the retail spell bar and a new window. */
		FIntRect DeckArea = FIntRect(2000, 1200, 2480, 1320);
		FIntRect BarArea = FIntRect(2000, 1000, 2400, 1040);
		FIntRect NewWindowArea = FIntRect(100, 100, 900, 700);
		TArray<int32> BarDrops;
		/** Stage E2 1b: retail's double click asked (every spell asked) and the open spell bar tab it fills (once each). */
		TArray<int32> BarAdds;
		TArray<int32> BarTab;
		TMap<int32, FPersonalUISpellDetails> Details;

		explicit FSpellsFixture(const TCHAR* Name)
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUISpells") / (FString(Name) + TEXT(".windows.json")));
			Deck.Init(0, PersonalUISpellsModel::DeckColumns * PersonalUISpellsModel::DeckRows);
			Env.DeckOn = [this] { return bDeckOn; };
			Env.DeckFourthRow = [this] { return bFourth; };
			Env.DeckSlotEmpty = [this](int32 I) { return Deck.IsValidIndex(I) && Deck[I] == 0; };
			Env.DeckBind = [this](int32 I, int32 Spell)
			{
				if (!Deck.IsValidIndex(I))
				{
					return false;
				}
				Deck[I] = Spell;
				return true;
			};
			Env.DeckDrop = [this](FVector2D At, int32 Spell, int32& OutSlot)
			{
				OutSlot = INDEX_NONE;
				const FIntPoint P(FMath::FloorToInt(At.X), FMath::FloorToInt(At.Y));
				if (!DeckArea.Contains(P))
				{
					return false;
				}
				// The grid as the deck draws it: the top row first; without the fourth row the data rows 0, 1, 2 top to bottom.
				const int32 Column = (P.X - DeckArea.Min.X) / 40, Shown = (P.Y - DeckArea.Min.Y) / 40;
				const int32 Row = bFourth ? (Shown == 0 ? 3 : Shown - 1) : Shown;
				OutSlot = Row * PersonalUISpellsModel::DeckColumns + Column;
				Deck[OutSlot] = Spell;
				return true;
			};
			Env.RetailDrop = [this](FVector2D At, int32 Spell)
			{
				if (BarArea.Contains(FIntPoint(FMath::FloorToInt(At.X), FMath::FloorToInt(At.Y))))
				{
					BarDrops.Add(Spell);
					return FString(TEXT("the spell bar"));
				}
				return FString();
			};
			Env.RetailBarAdd = [this](int32 Spell)
			{
				BarAdds.Add(Spell);
				if (BarTab.Contains(Spell))
				{
					return FString();
				}
				BarTab.Add(Spell);
				return FString(TEXT("the spell bar's open tab 1"));
			};
			Env.OverNewWindow = [this](FVector2D At) { return NewWindowArea.Contains(FIntPoint(FMath::FloorToInt(At.X), FMath::FloorToInt(At.Y))); };
			Env.Chat = [this](const FString& Text) { Chat.Add(Text); };
			Env.Notice = [this](const FString& Text) { Notices.Add(Text); };
			Env.SendFilters = [this](uint32 Value) { Filters.Add(Value); };
			Env.SendRemove = [this](int32 Spell) { Removed.Add(Spell); };
			Env.SendKeep = [this](int32 Wcid, int32 Amount) { Kept.Add({Wcid, Amount}); };
			Env.Ask = [this](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
			{
				Asked.Add(Form);
				Answer = OnAnswer;
				return true;
			};
			Env.Details = [this](int32 Id) { return Details.FindRef(Id); };
			static const FSlateColorBrush Icon(FLinearColor(FColor(0x8a, 0x5a, 0x2a)));
			Env.Icon = [](int32) -> const FSlateBrush* { return &Icon; };
			Details.Add(12, PersonalUISpellsModel::ParseExamination(LifeExamination(), TEXT("Increases damage the target takes from acid by 185%.")));
			PersonalUISpells::SetEnvForTests(&Env);
		}
		~FSpellsFixture()
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUISpells::SetEnvForTests(nullptr);
			PersonalUISpells::SetSnapshotForTests(nullptr);
			PersonalUISpells::ForgetClosedWindows();
			SPersonalUISpellsPage::SetLabelsForTests(FString());
			PersonalUIControls::SetListInPlaceForTests(false);
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
		}
	};

	int32 Section()
	{
		return PersonalUIMenu::FindSection(TEXT("Spells"));
	}

	TSharedPtr<SPersonalUISpellsPage> PageOf(const FString& Id)
	{
		TSharedPtr<SPersonalUISpellsPage> Found;
		for (const TSharedRef<SPersonalUISpellsPage>& P : PersonalUISpells::Pages())
		{
			if (P->GetWindowId() == Id)
			{
				Found = P;
			}
		}
		return Found;
	}

	FString Open(EPersonalUISpellsPage Page, bool bNew = true)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		if (bNew || Front.IsEmpty())
		{
			return PersonalUIMenu::OpenNew(Section(), int32(Page), Front, TEXT("test"));
		}
		PersonalUIMenu::Show(Front, Section(), int32(Page), TEXT("test"));
		return Front;
	}

	FString Names(const FPersonalUISpellsSnapshot& S, const TArray<int32>& Ids)
	{
		TArray<FString> Out;
		for (const int32 Id : Ids)
		{
			const FPersonalUISpell* Spell = S.FindSpell(Id);
			Out.Add(Spell ? Spell->Name : FString::FromInt(Id));
		}
		return FString::Join(Out, TEXT(", "));
	}

	FString Join(const TArray<FString>& Parts)
	{
		return FString::Join(Parts, TEXT(", "));
	}

	FString TextOf(const TSharedPtr<SWidget>& W)
	{
		// The first text block under a widget.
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

	/** Every text block's text under a widget, in order, joined by spaces (a paragraph of several lines). */
	FString AllTextOf(const TSharedPtr<SWidget>& W)
	{
		if (!W)
		{
			return FString();
		}
		if (W->GetType() == FName(TEXT("STextBlock")))
		{
			return StaticCastSharedPtr<STextBlock>(W)->GetText().ToString();
		}
		FString Out;
		FChildren* Children = W->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			const FString T = AllTextOf(Children->GetChildAt(I));
			if (!T.IsEmpty())
			{
				Out += (Out.IsEmpty() ? TEXT("") : TEXT(" ")) + T;
			}
		}
		return Out;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Logic (-nullrhi)

// The spellbook's order, the filters' bits and rules, the description lines from the client's examination text, the components'
// groups and held counts, Keep, and where a double click puts a spell on the Action Deck.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISpellsModelTest, "ACE.Personal.UI.Spells.Model",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISpellsModelTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISpellsTests;
	using namespace PersonalUISpellsModel;
	const FPersonalUISpellsSnapshot S = MakeSnapshot();
	TArray<int32> All;
	for (const FPersonalUISpell& Spell : S.Spells)
	{
		All.Add(Spell.Id);
	}
	// The list and its order: DisplayOrder, then the id (Life and War share 10); each spell once; a spell the DAT does not know as
	// retail's row names it.
	TestEqual(TEXT("Order: DisplayOrder, then the id"), Names(S, All),
		FString(TEXT("Spell 99, Void Spell Eight, Life Spell Seven, War Spell Seven, Item Spell Two, Creature Spell One, Spell Without a School")));
	TestEqual(TEXT("All shown with every filter on (0x3FFF)"), Shown(S).Num(), 7);

	// The filters' bits as the server keeps them (ACESpellbookFilters): Creature, Item, Life, War in bits 0 to 3, levels 1 to 8 in
	// 4 to 11, Void in 13.
	TestTrue(TEXT("Bit 0 is Creature"), IsSchoolOn(0x0001u, 4) && !IsSchoolOn(0x0001u, 1));
	TestTrue(TEXT("Bit 1 is Item"), IsSchoolOn(0x0002u, 3));
	TestTrue(TEXT("Bit 2 is Life"), IsSchoolOn(0x0004u, 2));
	TestTrue(TEXT("Bit 3 is War"), IsSchoolOn(0x0008u, 1));
	TestTrue(TEXT("Bit 13 is Void"), IsSchoolOn(0x2000u, 5));
	TestTrue(TEXT("Bit 4 is level 1, bit 11 level 8"), IsLevelOn(0x0010u, 1) && IsLevelOn(0x0800u, 8) && !IsLevelOn(0x0010u, 2));
	TestEqual(TEXT("Life off: bit 2 cleared"), WithSchool(0x3FFFu, 2, false), 0x3FFBu);
	TestEqual(TEXT("Void off: bit 13 cleared"), WithSchool(0x3FFFu, 5, false), 0x1FFFu);
	TestEqual(TEXT("Level 7 off: bit 10 cleared"), WithLevel(0x3FFFu, 7, false), 0x3BFFu);
	TestEqual(TEXT("Life on again"), WithSchool(0x3FFBu, 2, true), 0x3FFFu);
	TestEqual(TEXT("The reserved ninth level's bit (12) is kept"), WithSchool(0x1000u, 4, true), 0x1001u);

	// Each filter alone, both together, nothing checked.
	FPersonalUISpellsSnapshot F = S;
	F.Filters = WithSchool(0x3FFFu, 2, false);
	TestEqual(TEXT("Life off: the Life spell goes"), Names(F, Shown(F)), FString(TEXT("Spell 99, Void Spell Eight, War Spell Seven, Item Spell Two, Creature Spell One, Spell Without a School")));
	F.Filters = WithLevel(0x3FFFu, 7, false);
	TestEqual(TEXT("Level 7 off: both level 7 spells go"), Names(F, Shown(F)), FString(TEXT("Spell 99, Void Spell Eight, Item Spell Two, Creature Spell One, Spell Without a School")));
	F.Filters = WithLevel(WithSchool(0u, 2, true), 7, true);
	TestEqual(TEXT("Only Life and level 7: the Life spell, and the spells with no school or level (as retail)"), Names(F, Shown(F)),
		FString(TEXT("Spell 99, Life Spell Seven, Spell Without a School")));
	F.Filters = WithSchool(0u, 2, true);
	TestEqual(TEXT("Life with no level: only the spells with no level"), Names(F, Shown(F)), FString(TEXT("Spell 99, Spell Without a School")));
	F.Filters = 0u;
	TestEqual(TEXT("Nothing checked: the list is empty"), Shown(F).Num(), 0);
	F.Filters = 0x1000u;
	TestEqual(TEXT("Nothing checked (the reserved bit alone): empty"), Shown(F).Num(), 0);

	// The description lines from the client's examination text.
	const FPersonalUISpellDetails D = ParseExamination(LifeExamination(), FString());
	TestTrue(TEXT("Details: known"), D.bKnown);
	TestEqual(TEXT("School"), D.School, FString(TEXT("Life Magic")));
	TestEqual(TEXT("Difficulty"), D.Difficulty, FString(TEXT("325")));
	TestEqual(TEXT("Base Mana"), D.BaseMana, FString(TEXT("70")));
	TestEqual(TEXT("Range"), D.Range, FString(TEXT("5.0 m + 0.250 m per skill point")));
	TestEqual(TEXT("Base Duration"), D.Duration, FString(TEXT("240 seconds")));
	TestEqual(TEXT("Description (from the examination when the description alone is not given)"), D.Description, FString(TEXT("Increases damage the target takes from acid by 185%.")));
	TestEqual(TEXT("Ingredients"), D.Ingredients, FString(TEXT("Ingredients: Platinum Scarab, Prismatic Taper (4)")));
	const FPersonalUISpellDetails Self = ParseExamination(TEXT("War Magic\nDifficulty: 50\nBase mana: 10\nTarget: Self\n\nA spell on oneself.\nOn two lines."),
		TEXT("A spell on oneself.\nOn two lines."));
	TestEqual(TEXT("Target: Self shows Self as the range"), Self.Range, FString(TEXT("Self")));
	TestEqual(TEXT("No duration: the dash"), Self.Duration, Dash());
	TestEqual(TEXT("No ingredients: empty"), Self.Ingredients, FString());
	TestEqual(TEXT("The description with its line break"), Self.Description, FString(TEXT("A spell on oneself.\nOn two lines.")));
	const FPersonalUISpellDetails NoRange = ParseExamination(TEXT("Item Enchantment\nDifficulty: 1\nBase mana: 5\n\nText.\n\nIngredients: Lead Scarab"), TEXT("Text."));
	TestEqual(TEXT("No range and not on oneself: the dash"), NoRange.Range, Dash());
	TestEqual(TEXT("One ingredient"), NoRange.Ingredients, FString(TEXT("Ingredients: Lead Scarab")));
	TestFalse(TEXT("No examination: not known"), ParseExamination(FString(), FString()).bKnown);

	// Components: held over several packs (a stack size 0 counts 1, other items not), Keep. Stage E2 1b and E3 1b: the eleven
	// components the page lists, in their order (the scarabs by spell level, Prismatic Taper, Chorizite), one list with no groups.
	TArray<FString> Listed;
	for (const FPersonalUIComponent& C : S.Components)
	{
		Listed.Add(C.Name);
	}
	TestEqual(TEXT("The eleven, in order (Chorizite last)"), Join(Listed), FString(TEXT("Lead Scarab, Iron Scarab, Copper Scarab, Silver Scarab, Gold Scarab, Pyreal Scarab, ")
		TEXT("Platinum Scarab, Diamond Scarab, Mana Scarab, Prismatic Taper, Chorizite")));
	TestTrue(TEXT("Chorizite listed, held 0 when none carried"), S.FindComponent(693) && S.FindComponent(693)->Held == 0);
	TestTrue(TEXT("No other component, even carried (Dark Scarab, Hyssop)"), !S.FindComponent(7300) && !S.FindComponent(7299));
	TestEqual(TEXT("Held over two packs: Copper Scarab 30 + 15"), S.FindComponent(691)->Held, 45);
	TestEqual(TEXT("Held: a stack size 0 counts 1"), S.FindComponent(689)->Held, 1);
	TestEqual(TEXT("Held: 0 when none carried, the row still listed"), S.FindComponent(686)->Held, 0);
	PersonalUISpellsModel::FSource Fewer = MakeSource();
	Fewer.Components.RemoveAll([](const PersonalUISpellsModel::FComponentInfo& C) { return C.Name == TEXT("Mana Scarab"); });
	FPersonalUISpellsSnapshot FewerS;
	PersonalUISpellsModel::Read(Fewer, FewerS);
	TestEqual(TEXT("A component the DAT does not have is left out (ten)"), FewerS.Components.Num(), 10);
	TestEqual(TEXT("Held: Prismatic Taper"), S.FindComponent(1650)->Held, 100);
	TestEqual(TEXT("Keep from the server's table"), S.FindComponent(691)->Keep, 25);
	TestEqual(TEXT("Keep 0 when the table has none"), S.FindComponent(1650)->Keep, 0);
	TestEqual(TEXT("Group names"), Join({GroupName(1), GroupName(2), GroupName(3), GroupName(4), GroupName(5), GroupName(6), GroupName(7), GroupName(0)}),
		FString(TEXT("Scarabs, Herbs, Powders, Potions, Talismans, Tapers, Peas, Other Components")));

	// Keep: the number in the field, 0 to 5,000, sent only when it changes.
	TestTrue(TEXT("Keep 40 from 25: sent"), PlanKeep(TEXT("40"), 25, 5000).bSend && PlanKeep(TEXT("40"), 25, 5000).Amount == 40);
	TestFalse(TEXT("Keep 25 from 25: not sent"), PlanKeep(TEXT("25"), 25, 5000).bSend);
	TestEqual(TEXT("Keep above 5,000: 5,000"), PlanKeep(TEXT("99999"), 0, KeepLimit(1)).Amount, 5000);
	TestEqual(TEXT("a taper's Keep: 40,000 (package check, 2026-12-12)"), PlanKeep(TEXT("40000"), 5000, KeepLimit(TypeTaper)).Amount, 40000);
	TestEqual(TEXT("a taper's Keep above 40,000: 40,000"), PlanKeep(TEXT("99999"), 0, KeepLimit(TypeTaper)).Amount, 40000);
	for (int32 Type = 0; Type <= 8; ++Type)
	{
		TestEqual(FString::Printf(TEXT("the limit of type %d"), Type), KeepLimit(Type), Type == 6 ? 40000 : 5000);
	}
	TestEqual(TEXT("Keep with letters: the digits"), PlanKeep(TEXT("1a2"), 0, 5000).Amount, 12);
	TestTrue(TEXT("Keep empty: 0 (sent when it was more)"), PlanKeep(TEXT(""), 25, 5000).bSend && PlanKeep(TEXT(""), 25, 5000).Amount == 0);
	TestEqual(TEXT("Keep's text: no commas"), KeepText(1200), FString(TEXT("1200")));

	// The Action Deck: the first row is the bottom one (data row 2), then the rows above it (1, 0, and 3 when shown).
	TArray<int32> Deck;
	Deck.Init(0, 48);
	auto Empty = [&Deck](int32 I) { return Deck[I] == 0; };
	TestEqual(TEXT("Empty deck: the first row's first slot (24)"), FirstEmptySlot(false, Empty), 24);
	for (int32 I = 24; I < 28; ++I)
	{
		Deck[I] = 1;
	}
	TestEqual(TEXT("The first row part filled: its first empty slot from the left"), FirstEmptySlot(false, Empty), 28);
	Deck[30] = 1;
	TestEqual(TEXT("A gap in the first row is taken first"), FirstEmptySlot(false, Empty), 28);
	for (int32 I = 24; I < 36; ++I)
	{
		Deck[I] = 1;
	}
	TestEqual(TEXT("The first row full: the next row up (data row 1)"), FirstEmptySlot(false, Empty), 12);
	for (int32 I = 0; I < 36; ++I)
	{
		Deck[I] = 1;
	}
	TestEqual(TEXT("Three rows full, no fourth row: none"), FirstEmptySlot(false, Empty), INDEX_NONE);
	TestEqual(TEXT("Three rows full, the fourth row shown: its first slot (36)"), FirstEmptySlot(true, Empty), 36);
	TestEqual(TEXT("Deck order: 48 slots with the fourth row"), DeckOrder(true).Num(), 48);
	TestEqual(TEXT("Deck order without it: 36"), DeckOrder(false).Num(), 36);
	TestEqual(TEXT("Slot words"), DeckSlotWords(14, false), FString(TEXT("row 2 from the bottom, slot 3 from the left (deck slot 14)")));
	return true;
}

// The pages in main menu windows on the made-up character: the list and the selection, the filters and what is sent, the
// description box, a double click and a drag onto the Action Deck, the right-click menu and its question, the components, Keep,
// the toggle, and the bar only when there is something to scroll.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISpellsPageTest, "ACE.Personal.UI.Spells.Page",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISpellsPageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISpellsTests;
	FSpellsFixture F(TEXT("Page"));
	FPersonalUISpellsSnapshot S = MakeSnapshot();
	PersonalUISpells::SetSnapshotForTests(&S);

	// --- Spellbook: the list, the first spell selected when the page opens.
	FString Id = Open(EPersonalUISpellsPage::Spellbook);
	TSharedPtr<SPersonalUISpellsPage> P = PageOf(Id);
	if (!TestTrue(TEXT("The Spellbook page"), P.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("Headings"), Join(P->GetHeadingTexts()), FString(TEXT("Spells, Schools, Levels, Spell Description")));
	TestEqual(TEXT("The list in retail's order"), Names(S, P->GetShownIds()),
		FString(TEXT("Spell 99, Void Spell Eight, Life Spell Seven, War Spell Seven, Item Spell Two, Creature Spell One, Spell Without a School")));
	TestEqual(TEXT("A row per spell, each with its icon"), P->GetSpellRows().Num(), 7);
	TestTrue(TEXT("The rows have their icon box"), P->GetSpellRows().Num() && P->GetSpellRows()[0]->GetIconBox().IsValid());
	TestEqual(TEXT("The first spell is selected when the page opens"), P->GetSelectedSpell(), 99);
	TestTrue(TEXT("Its row is drawn selected"), P->GetSpellRow(99) && P->GetSpellRow(99)->IsSelected());
	TestEqual(TEXT("Five school check boxes, eight level check boxes"), P->GetSchoolChecks().Num() * 100 + P->GetLevelChecks().Num(), 508);
	TestEqual(TEXT("School check boxes in the card's order"), TextOf(P->GetSchoolChecks()[0]) + TEXT(",") + TextOf(P->GetSchoolChecks()[1]) + TEXT(",") + TextOf(P->GetSchoolChecks()[2])
		+ TEXT(",") + TextOf(P->GetSchoolChecks()[3]) + TEXT(",") + TextOf(P->GetSchoolChecks()[4]), FString(TEXT("Creature,Item,Life,War,Void")));
	TestTrue(TEXT("All checked (the server's 0x3FFF)"), P->GetSchoolChecks()[2]->IsChecked() && P->GetLevelChecks()[6]->IsChecked());

	// A click selects; the box shows the spell; kept while the window is open (another page and back), forgotten when it closes.
	P->GetSpellRow(12)->Click();
	TestEqual(TEXT("A click selects"), P->GetSelectedSpell(), 12);
	TestEqual(TEXT("The box: the name"), TextOf(P->GetInsetName()), FString(TEXT("Life Spell Seven")));
	TestTrue(TEXT("The box: the icon"), P->GetInsetIcon().IsValid());
	TArray<FString> Lines;
	for (const TSharedPtr<SPersonalUICharacterRow>& Row : P->GetInsetRows())
	{
		Lines.Add(Row->GetLabelText() + TEXT(": ") + Row->GetValueText());
	}
	TestEqual(TEXT("The box: every row"), Join(Lines), FString(TEXT("School: Life Magic, Difficulty: 325, Base Mana: 70, Range: 5.0 m + 0.250 m per skill point, Base Duration: 240 seconds")));
	// At 16 css px the description takes two lines (2026-11-27), as the card wraps it.
	TestEqual(TEXT("The box: the description"), AllTextOf(P->GetDescriptionBox()), FString(TEXT("Increases damage the target takes from acid by 185%.")));
	TestEqual(TEXT("The box: the ingredients"), AllTextOf(P->GetIngredientsBox()), FString(TEXT("Ingredients: Platinum Scarab, Prismatic Taper (4)")));
	TestEqual(TEXT("The box's rows banded: School, Base Mana, Base Duration"), FString::Printf(TEXT("%d%d%d%d%d"), P->GetInsetRows()[0]->IsBand(), P->GetInsetRows()[1]->IsBand(),
		P->GetInsetRows()[2]->IsBand(), P->GetInsetRows()[3]->IsBand(), P->GetInsetRows()[4]->IsBand()), FString(TEXT("10101")));
	// UI fixes (2026-12-08): only the Character pages' shaded rows changed; the Spells box keeps 28%.
	TestEqual(TEXT("UI fixes: the Spells box's shaded rows stay at 28%"), P->GetInsetRows()[0]->GetBandAlpha(), .28f);
	P->GetSpellRow(13)->Click();
	Lines.Reset();
	for (const TSharedPtr<SPersonalUICharacterRow>& Row : P->GetInsetRows())
	{
		Lines.Add(Row->GetValueText());
	}
	TestEqual(TEXT("A spell the client has no examination for: the dashes"), Join(Lines), FString::Join(TArray<FString>{PersonalUISpellsModel::Dash(), PersonalUISpellsModel::Dash(), PersonalUISpellsModel::Dash(), PersonalUISpellsModel::Dash(), PersonalUISpellsModel::Dash()}, TEXT(", ")));
	PersonalUIMenu::Show(Id, Section(), int32(EPersonalUISpellsPage::Components), TEXT("test"));
	PersonalUIMenu::Show(Id, Section(), int32(EPersonalUISpellsPage::Spellbook), TEXT("test"));
	P = PageOf(Id);
	TestEqual(TEXT("The selection is kept while the window is open"), P->GetSelectedSpell(), 13);
	PersonalUIMenu::Close(Id, TEXT("test"));
	PersonalUISpells::ForgetClosedWindows();
	Id = Open(EPersonalUISpellsPage::Spellbook);
	P = PageOf(Id);
	TestEqual(TEXT("A new window: the first spell again"), P->GetSelectedSpell(), 99);

	// The filters: a click sends retail's value; the list follows; the selected spell hidden: the first shown is selected.
	P->GetSpellRow(12)->Click();
	P->GetSchoolChecks()[2]->Click();
	TestEqual(TEXT("Life off: sent to the server"), F.Filters.Num() ? F.Filters.Last() : 0u, 0x3FFBu);
	TestFalse(TEXT("Life off: the check box"), P->GetSchoolChecks()[2]->IsChecked());
	TestFalse(TEXT("Life off: the Life spell is gone"), P->GetShownIds().Contains(12));
	TestEqual(TEXT("Its selection moved to the first spell shown"), P->GetSelectedSpell(), 99);
	P->GetLevelChecks()[6]->Click();
	TestEqual(TEXT("Level 7 off too: sent"), F.Filters.Last(), 0x3BFBu);
	TestEqual(TEXT("Both: the list"), Names(S, P->GetShownIds()), FString(TEXT("Spell 99, Void Spell Eight, Item Spell Two, Creature Spell One, Spell Without a School")));
	P->GetSchoolChecks()[2]->Click();
	P->GetLevelChecks()[6]->Click();
	TestEqual(TEXT("Both on again"), F.Filters.Last(), 0x3FFFu);
	// Nothing checked: an empty list, no selection, an empty box.
	FPersonalUISpellsSnapshot None = S;
	None.Filters = 0u;
	PersonalUISpells::SetSnapshotForTests(&None);
	TestEqual(TEXT("Nothing checked: no rows"), P->GetSpellRows().Num(), 0);
	TestEqual(TEXT("Nothing checked: no selection"), P->GetSelectedSpell(), 0);
	TestTrue(TEXT("Nothing checked: the box is there, empty"), P->GetInset().IsValid() && !P->GetInsetName().IsValid() && P->GetInsetRows().Num() == 0 && !P->GetDescriptionBox().IsValid());
	// The filters are the character's (the server's value is read back): two characters, each its own.
	FPersonalUISpellsSnapshot A = S, B = S;
	A.Filters = PersonalUISpellsModel::WithLevel(PersonalUISpellsModel::WithSchool(0u, 2, true), 7, true);
	B.Filters = PersonalUISpellsModel::WithLevel(PersonalUISpellsModel::WithSchool(0u, 1, true), 1, true);
	PersonalUISpells::SetSnapshotForTests(&A);
	TestTrue(TEXT("Character A: Life and 7"), P->GetSchoolChecks()[2]->IsChecked() && !P->GetSchoolChecks()[3]->IsChecked() && P->GetLevelChecks()[6]->IsChecked() && !P->GetLevelChecks()[0]->IsChecked());
	PersonalUISpells::SetSnapshotForTests(&B);
	TestTrue(TEXT("Character B: War and 1"), !P->GetSchoolChecks()[2]->IsChecked() && P->GetSchoolChecks()[3]->IsChecked() && !P->GetLevelChecks()[6]->IsChecked() && P->GetLevelChecks()[0]->IsChecked());
	F.Filters.Reset();
	P->GetLevelChecks()[1]->Click();
	TestEqual(TEXT("Character B: level 2 on, sent with B's other bits"), F.Filters.Num() ? F.Filters.Last() : 0u, PersonalUISpellsModel::WithLevel(B.Filters, 2, true));
	PersonalUISpells::SetSnapshotForTests(&S);

	// A double click: the Action Deck's first empty slot (the bottom row from the left, then the rows above).
	P->GetSpellRow(12)->Click();
	P->GetSpellRow(12)->DoubleClick();
	TestEqual(TEXT("Double click, empty deck: slot 24 (the bottom row's first)"), F.Deck[24], 12);
	TestEqual(TEXT("And it stays selected"), P->GetSelectedSpell(), 12);
	for (int32 I = 25; I < 28; ++I)
	{
		F.Deck[I] = 7;
	}
	P->GetSpellRow(13)->DoubleClick();
	TestEqual(TEXT("Double click, the first row part filled: its first empty slot"), F.Deck[28], 13);
	P->GetSpellRow(12)->DoubleClick();
	TestEqual(TEXT("A spell already on the deck is added again"), F.Deck[29], 12);
	for (int32 I = 24; I < 36; ++I)
	{
		F.Deck[I] = F.Deck[I] ? F.Deck[I] : 7;
	}
	P->GetSpellRow(11)->DoubleClick();
	TestEqual(TEXT("Double click, the first row full: the next row up (slot 12)"), F.Deck[12], 11);
	for (int32 I = 0; I < 36; ++I)
	{
		F.Deck[I] = F.Deck[I] ? F.Deck[I] : 7;
	}
	const TArray<int32> Full = F.Deck;
	F.Chat.Reset();
	F.Notices.Reset();
	P->GetSpellRow(10)->DoubleClick();
	TestTrue(TEXT("Double click, a full deck: nothing added"), F.Deck == Full);
	// Stage G run 1 (2026-11-30): a full page of the Shortcut Menu shows a notice in place of the chat line "The Shortcut Menu is full.".
	TestEqual(TEXT("A full page: the notice"), Join(F.Notices), FString(PersonalUISpells::PageFullNotice));
	TestEqual(TEXT("A full page: no chat line"), F.Chat.Num(), 0);
	F.bFourth = true;
	P->GetSpellRow(10)->DoubleClick();
	TestEqual(TEXT("With the fourth row shown: its first slot (36)"), F.Deck[36], 10);
	F.bFourth = false;
	// Stage E2 1b: the Action Deck plugin off: retail's double click (the spell bar's open tab), no chat line.
	F.bDeckOn = false;
	F.Chat.Reset();
	F.Deck.Init(0, 48);
	P->GetSpellRow(10)->DoubleClick();
	TestTrue(TEXT("The Action Deck off: nothing on the deck"), !F.Deck.Contains(10));
	TestEqual(TEXT("The Action Deck off: retail's double click adds it to the open spell bar tab"), FString::JoinBy(F.BarAdds, TEXT(","), [](int32 V) { return FString::FromInt(V); }), FString(TEXT("10")));
	TestEqual(TEXT("The Action Deck off: no chat line"), F.Chat.Num(), 0);
	P->GetSpellRow(10)->DoubleClick();
	TestEqual(TEXT("The Action Deck off, the spell already on that tab: retail leaves it (asked again, nothing added)"), F.BarTab.Num(), 1);
	TestEqual(TEXT("And still no chat line"), F.Chat.Num(), 0);
	F.bDeckOn = true;
	P->GetSpellRow(12)->DoubleClick();
	TestEqual(TEXT("The Action Deck on with room: on the deck, not on the spell bar"), F.Deck[24], 12);
	TestEqual(TEXT("Not on the spell bar"), F.BarAdds.Num(), 2);

	// A drag: onto an Action Deck slot (bound there), onto the retail spell bar, onto a window of the new interface (nothing).
	PersonalUISpells::BeginDrag(14, FVector2D(300.0, 300.0));
	TestTrue(TEXT("A drag is going"), PersonalUISpells::IsDragging() && PersonalUISpells::DraggedSpell() == 14);
	PersonalUISpells::DragTo(FVector2D(2000.0 + 40.0 * 4 + 20.0, 1200.0 + 40.0 * 2 + 20.0));
	PersonalUISpells::DropAt(FVector2D(2000.0 + 40.0 * 4 + 20.0, 1200.0 + 40.0 * 2 + 20.0));
	TestEqual(TEXT("Dropped on the deck's bottom row, fifth slot: slot 28"), F.Deck[28], 14);
	TestFalse(TEXT("The drag ended"), PersonalUISpells::IsDragging());
	PersonalUISpells::BeginDrag(14, FVector2D(300.0, 300.0));
	PersonalUISpells::DropAt(FVector2D(2100.0, 1020.0));
	TestEqual(TEXT("Dropped on the retail spell bar"), Join({FString::JoinBy(F.BarDrops, TEXT(","), [](int32 V) { return FString::FromInt(V); })}), FString(TEXT("14")));
	const TArray<int32> Before = F.Deck;
	PersonalUISpells::BeginDrag(14, FVector2D(300.0, 300.0));
	TestEqual(TEXT("Dropped on a window of the new interface: nothing takes it"), PersonalUISpells::DropSpell(14, FVector2D(400.0, 400.0), TEXT("test")), FString());
	TestTrue(TEXT("And nothing changed"), F.Deck == Before && F.BarDrops.Num() == 1);
	PersonalUISpells::CancelDrag();

	// The right-click menu (2026-11-30, the audit: Add to Shortcut Menu, Remove from Spellbook; no Examine); Remove's question; Remove
	// sends retail's remove; Cancel and Escape send nothing.
	P->OpenSpellMenu(13, FVector2D(200.0, 200.0));
	const TSharedPtr<SPersonalUIMenu> Menu = P->GetMenu();
	TestTrue(TEXT("The right-click menu opens"), Menu.IsValid());
	TestEqual(TEXT("The right click selects the spell"), P->GetSelectedSpell(), 13);
	TestTrue(TEXT("Its rows: Examine, Add to Shortcut Menu, Remove from Spellbook"), Menu.IsValid() && Menu->GetItems().Num() == 3 && Menu->GetItems()[0].Text == TEXT("Examine")
		&& Menu->GetItems()[1].Text == TEXT("Add to Shortcut Menu") && Menu->GetItems()[2].Text == TEXT("Remove from Spellbook"));
	if (Menu)
	{
		Menu->Pick(2);
	}
	if (TestEqual(TEXT("Remove from Spellbook asks first"), F.Asked.Num(), 1))
	{
		TestEqual(TEXT("Its title"), F.Asked[0].Title, FString(TEXT("Remove Spell")));
		TestEqual(TEXT("Its text"), F.Asked[0].Text.Replace(TEXT("<Name>"), TEXT("")).Replace(TEXT("</>"), TEXT("")), FString(TEXT("Remove War Spell Seven from the Spellbook?")));
		TestEqual(TEXT("Its buttons: Cancel, then Remove"), Join(F.Asked[0].Buttons), FString(TEXT("Cancel, Remove")));
		TestEqual(TEXT("Escape and the close box answer Cancel"), F.Asked[0].Cancel, FString(TEXT("Cancel")));
	}
	TestTrue(TEXT("The question is open"), PersonalUISpells::IsQuestionOpen());
	PersonalUISpells::AnswerQuestion(TEXT("Cancel"));
	TestEqual(TEXT("Cancel: nothing sent"), F.Removed.Num(), 0);
	PersonalUISpells::AskRemove(13, TEXT("test"));
	PersonalUISpells::AnswerQuestion(TEXT("escape"));
	TestEqual(TEXT("Escape: nothing sent"), F.Removed.Num(), 0);
	PersonalUISpells::AskRemove(13, TEXT("test"));
	PersonalUISpells::AnswerQuestion(TEXT("close"));
	TestEqual(TEXT("The close box: nothing sent"), F.Removed.Num(), 0);
	PersonalUISpells::AskRemove(13, TEXT("test"));
	PersonalUISpells::AnswerQuestion(TEXT("Remove"));
	TestEqual(TEXT("Remove: retail's remove with the spell"), FString::JoinBy(F.Removed, TEXT(","), [](int32 V) { return FString::FromInt(V); }), FString(TEXT("13")));
	TestFalse(TEXT("The question is closed"), PersonalUISpells::IsQuestionOpen());
	// The server's answer takes the spell out of the book: the list follows.
	FPersonalUISpellsSnapshot Removed = S;
	Removed.Spells.RemoveAll([](const FPersonalUISpell& Spell) { return Spell.Id == 13; });
	PersonalUISpells::SetSnapshotForTests(&Removed);
	TestFalse(TEXT("The removed spell leaves the list"), P->GetShownIds().Contains(13));
	TestEqual(TEXT("Its selection moves to the first spell"), P->GetSelectedSpell(), 99);
	PersonalUISpells::SetSnapshotForTests(&S);

	// The bar only when there is something to scroll; the rows keep their width.
	P->SlatePrepass(1.f);
	TestFalse(TEXT("Seven spells fit: no bar"), P->GetScrollBox() && P->GetScrollBox()->IsNeeded());
	const int32 RowWidth = P->GetSpellRows().Num() ? FMath::RoundToInt(P->GetSpellRows()[0]->GetDesiredSize().X) : 0;
	FPersonalUISpellsSnapshot Many = S;
	for (int32 I = 0; I < 20; ++I)
	{
		FPersonalUISpell Extra;
		Extra.Id = 1000 + I;
		Extra.Name = FString::Printf(TEXT("Extra Spell %d"), I);
		Extra.School = 2;
		Extra.Level = 1;
		Extra.Order = 100 + I;
		Many.Spells.Add(Extra);
	}
	PersonalUISpells::SetSnapshotForTests(&Many);
	P->SlatePrepass(1.f);
	TestTrue(TEXT("27 spells: the bar"), P->GetScrollBox() && P->GetScrollBox()->IsNeeded());
	TestEqual(TEXT("The rows keep their width"), P->GetSpellRows().Num() ? FMath::RoundToInt(P->GetSpellRows()[0]->GetDesiredSize().X) : -1, RowWidth);
	PersonalUISpells::SetSnapshotForTests(&S);

	// --- Components: the groups and rows, held, Keep, the toggle.
	PersonalUIMenu::Show(Id, Section(), int32(EPersonalUISpellsPage::Components), TEXT("test"));
	P = PageOf(Id);
	if (!TestTrue(TEXT("The Components page"), P.IsValid() && P->GetPage() == EPersonalUISpellsPage::Components))
	{
		return false;
	}
	TestEqual(TEXT("Headings: the right column's only (no group headings)"), Join(P->GetHeadingTexts()), FString(TEXT("Components")));
	TestEqual(TEXT("The eleven components, in order"), FString::JoinBy(P->GetComponentIds(), TEXT(","), [](int32 V) { return FString::FromInt(V); }),
		FString(TEXT("686,688,691,690,687,692,8897,689,37155,1650,693")));
	TestEqual(TEXT("The head's texts"), TextOf(P->GetHeadBoxes()[0]) + TEXT(",") + TextOf(P->GetHeadBoxes()[1]) + TEXT(",") + TextOf(P->GetHeadBoxes()[2]), FString(TEXT("Component,Held,Keep")));
	TestEqual(TEXT("A row's name"), TextOf(P->GetComponentName(691)), FString(TEXT("Copper Scarab")));
	TestEqual(TEXT("Held, over every pack"), TextOf(P->GetComponentHeld(691)), FString(TEXT("45")));
	TestEqual(TEXT("Held 0 when none"), TextOf(P->GetComponentHeld(686)), FString(TEXT("0")));
	TestFalse(TEXT("A component carried but not listed has no row"), P->GetComponentRow(7300).IsValid());
	TestTrue(TEXT("Each row has its slot"), P->GetComponentSlot(1650).IsValid());
	TestEqual(TEXT("Keep fields show the server's amounts"), P->GetKeepField(691)->GetText().ToString() + TEXT(",") + P->GetKeepField(1650)->GetText().ToString(), FString(TEXT("25,0")));
	// Typing sends nothing; Enter sends a changed amount; losing the keyboard sends a changed one; Escape sends nothing.
	P->GetKeepField(691)->SetText(FText::FromString(TEXT("40")));
	TestEqual(TEXT("Typing: nothing sent"), F.Kept.Num(), 0);
	P->OnKeepCommitted(691, TEXT("40"), ETextCommit::OnEnter);
	TestTrue(TEXT("Enter: sent"), F.Kept.Num() == 1 && F.Kept[0].Key == 691 && F.Kept[0].Value == 40);
	TestEqual(TEXT("The field shows it"), P->GetKeepField(691)->GetText().ToString(), FString(TEXT("40")));
	P->OnKeepCommitted(691, TEXT("40"), ETextCommit::OnUserMovedFocus);
	TestEqual(TEXT("The keyboard lost with the same amount: nothing sent"), F.Kept.Num(), 1);
	P->OnKeepCommitted(1650, TEXT("200"), ETextCommit::OnUserMovedFocus);
	TestTrue(TEXT("The keyboard lost with a new amount: sent"), F.Kept.Num() == 2 && F.Kept[1].Key == 1650 && F.Kept[1].Value == 200);
	P->GetKeepField(689)->SetText(FText::FromString(TEXT("77")));
	P->OnKeepCommitted(689, TEXT("77"), ETextCommit::OnCleared);
	TestEqual(TEXT("Escape: nothing sent"), F.Kept.Num(), 2);
	TestEqual(TEXT("Escape: the field shows the amount again"), P->GetKeepField(689)->GetText().ToString(), FString(TEXT("0")));
	P->OnKeepCommitted(689, TEXT("9999"), ETextCommit::OnEnter);
	TestTrue(TEXT("Above 5,000: 5,000 sent"), F.Kept.Num() == 3 && F.Kept[2].Value == 5000);
	TestTrue(TEXT("The toggle is there, available (automation build 2)"), P->GetToggle().IsValid() && P->IsToggleAvailable());
	P->SlatePrepass(1.f);
	TestFalse(TEXT("The eleven fit (534 of 566 css px): no bar"), P->GetScrollBox() && P->GetScrollBox()->IsNeeded());

	// --- Stage E2 1b: a spell learned (as retail's spellbook takes it).
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUISpells::ForgetClosedWindows();
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
	FPersonalUISpellsSnapshot Learned = S;
	FPersonalUISpell New;
	New.Id = 77;
	New.Name = TEXT("Newly Learned Item Spell");
	New.School = 3;
	New.Level = 2;
	New.Order = 15;
	Learned.Spells.Add(New);
	PersonalUISpellsModel::Sort(Learned.Spells);
	PersonalUISpells::SetSnapshotForTests(&Learned);
	PersonalUISpells::OnSpellLearned(77, TEXT("test"));
	FString Front = PersonalUIMenu::FrontWindow();
	TestTrue(TEXT("Learned, the filters admit it: the Spellbook page shows"), !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == Section()
		&& PersonalUIMenu::PageOf(Front) == int32(EPersonalUISpellsPage::Spellbook));
	P = PageOf(Front);
	TestEqual(TEXT("Learned: the spell is selected"), P ? P->GetSelectedSpell() : 0, 77);
	TestEqual(TEXT("Learned: the box shows it"), P ? TextOf(P->GetInsetName()) : FString(), FString(TEXT("Newly Learned Item Spell")));
	TestEqual(TEXT("Learned: its row waits to be revealed in that window"), PersonalUISpells::TakeReveal(Front), 77);
	// A window on Components: it shows Spellbook with the spell selected.
	PersonalUIMenu::Show(Front, Section(), int32(EPersonalUISpellsPage::Components), TEXT("test"));
	PersonalUISpells::OnSpellLearned(12, TEXT("test"));
	TestEqual(TEXT("Learned with the window on Components: it shows Spellbook"), PersonalUIMenu::PageOf(Front), int32(EPersonalUISpellsPage::Spellbook));
	TestEqual(TEXT("And selects the spell"), PageOf(Front) ? PageOf(Front)->GetSelectedSpell() : 0, 12);
	// A window already on Spellbook with another spell selected: the box follows.
	PageOf(Front)->GetSpellRow(13)->Click();
	PersonalUISpells::OnSpellLearned(77, TEXT("test"));
	TestEqual(TEXT("Learned with Spellbook showing another spell: the box shows the learned one"), TextOf(PageOf(Front)->GetInsetName()), FString(TEXT("Newly Learned Item Spell")));
	// Hidden by the filters: nothing opens, nothing is selected (as retail).
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUISpells::ForgetClosedWindows();
	FPersonalUISpellsSnapshot Hidden = Learned;
	Hidden.Filters = PersonalUISpellsModel::WithSchool(0x3FFFu, 3, false);
	PersonalUISpells::SetSnapshotForTests(&Hidden);
	PersonalUISpells::OnSpellLearned(77, TEXT("test"));
	TestEqual(TEXT("Learned, the filters hide it: no window opens"), PersonalUIMenu::OpenWindows().Num(), 0);
	const FString Open2 = Open(EPersonalUISpellsPage::Spellbook);
	TestTrue(TEXT("Hidden: not selected (the first spell shown is)"), PageOf(Open2) && PageOf(Open2)->GetSelectedSpell() != 77);
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUISpells::ForgetClosedWindows();
	PersonalUISpells::OnSpellLearned(15, TEXT("test"));
	TestEqual(TEXT("A spell with no school or level: nothing opens (as retail)"), PersonalUIMenu::OpenWindows().Num(), 0);
	PersonalUISpells::SetSnapshotForTests(&S);
	return true;
}

// Retail's spell panel with the new interface on and off.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISpellsTakeoverTest, "ACE.Personal.UI.Spells.Takeover",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISpellsTakeoverTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISpellsTests;
	FSpellsFixture F(TEXT("Takeover"));
	FPersonalUISpellsSnapshot S = MakeSnapshot();
	PersonalUISpells::SetSnapshotForTests(&S);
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
	const TCHAR* Spells = TEXT("SpellManagementPanel_Field");
	auto FrontShows = [&](EPersonalUISpellsPage Page)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		return !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == Section() && PersonalUIMenu::PageOf(Front) == int32(Page);
	};

	PersonalUIMenu::RegisterKeys();
	FPersonalNewInterface::SetActive(true);
	TestEqual(TEXT("nine retail pages taken over: the inventory, the skill panel, Character Information, the spell panel, (stage E3) the Quests panel and the book window and (stage E4) the social panel, (stage E5) the options panel, (map build 2) the World panel"), FPersonalNewInterface::NumTakeovers(), 9);
	struct FCase { const TCHAR* Tab; EPersonalUISpellsPage Page; };
	for (const FCase& C : {FCase{TEXT("SpellbookPage"), EPersonalUISpellsPage::Spellbook}, FCase{TEXT("SpellComponentPage"), EPersonalUISpellsPage::Components}})
	{
		// The Spellbook and Components keys (ToggleGameplayPanel with the tab).
		Binder->ToggleGameplayPanel(Spells, C.Tab);
		TestFalse(FString::Printf(TEXT("%s: the retail panel stays closed"), C.Tab), Visible(Panel) && Visible(Spells));
		TestTrue(FString::Printf(TEXT("%s: the new page shows"), C.Tab), FrontShows(C.Page));
		Binder->ToggleGameplayPanel(Spells, C.Tab);
		TestTrue(FString::Printf(TEXT("%s again: it closes"), C.Tab), PersonalUIMenu::OpenWindows().Num() == 0);
	}
	// The toolbar's button (ShowPanelPage, no tab): Spellbook, the Spells key's page; a window on the section comes to the front.
	Binder->OpenGameplayPanel(Spells);
	TestFalse(TEXT("the toolbar's button: the retail panel stays closed"), Visible(Panel) && Visible(Spells));
	TestTrue(TEXT("the toolbar's button: Spellbook"), FrontShows(EPersonalUISpellsPage::Spellbook));
	PersonalUIMenu::OnPageTab(PersonalUIMenu::FrontWindow(), int32(EPersonalUISpellsPage::Components));
	Binder->OpenGameplayPanel(Spells);
	TestTrue(TEXT("the toolbar's button with the section open: it stays on its page"), FrontShows(EPersonalUISpellsPage::Components) && PersonalUIMenu::OpenWindows().Num() == 1);
	PersonalUIMenu::CloseAll(TEXT("test"));

	// With the new interface off: retail's panel as before.
	FPersonalNewInterface::SetActive(false);
	Binder->ToggleGameplayPanel(Spells, TEXT("SpellbookPage"));
	TestTrue(TEXT("new interface off: the retail spell panel opens"), Visible(Panel) && Visible(Spells));
	TestEqual(TEXT("new interface off: no main menu window"), PersonalUIMenu::OpenWindows().Num(), 0);
	Binder->ToggleGameplayPanel(Spells, TEXT("SpellbookPage"));
	TestFalse(TEXT("new interface off: and closes"), Visible(Panel));
	PersonalUIMenu::UnregisterKeys();
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pictures (-RenderOffscreen)

namespace PersonalUISpellsTests
{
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

	/**
	 * A made-up snapshot laid out as a reference (spells_rects.json at 100%): the list's spells (more than fit, as the reference's
	 * bar shows), the filters checked, the selected spell's lines; the components with their held counts in the reference's
	 * groups, and a group after them below the view (the reference's bar shows more).
	 */
	FPersonalUISpellsSnapshot FromReference(const FString& Name, const TSharedPtr<FJsonObject>& Page, int32& OutSelected, FPersonalUISpellDetails& OutDetails)
	{
		FPersonalUISpellsSnapshot S;
		S.bValid = true;
		OutSelected = 0;
		if (Name == TEXT("Spells_Spellbook"))
		{
			S.Filters = 0u;
			for (const TSharedPtr<FJsonObject>& C : Objects(Page, TEXT("checks")))
			{
				if (!C->GetBoolField(TEXT("checked")))
				{
					continue;
				}
				const FString T = C->GetStringField(TEXT("text"));
				for (const int32 School : PersonalUISpellsModel::SchoolsInPageOrder())
				{
					if (PersonalUISpellsModel::SchoolLabel(School) == T)
					{
						S.Filters = PersonalUISpellsModel::WithSchool(S.Filters, School, true);
					}
				}
				if (T.IsNumeric())
				{
					S.Filters = PersonalUISpellsModel::WithLevel(S.Filters, FCString::Atoi(*T), true);
				}
			}
			int32 Id = 100;
			for (const FRefText& Row : RefTexts(Page, TEXT("list_rows"), TEXT("text")))
			{
				FPersonalUISpell Spell;
				Spell.Id = ++Id;
				Spell.Name = Row.Text;
				Spell.School = 2;
				Spell.Level = 7;
				Spell.Order = uint32(Id);
				S.Spells.Add(Spell);
			}
			for (const TSharedPtr<FJsonObject>& Row : Objects(Page, TEXT("list_rows")))
			{
				if (Row->GetBoolField(TEXT("selected")))
				{
					for (const FPersonalUISpell& Spell : S.Spells)
					{
						OutSelected = Spell.Name == Row->GetStringField(TEXT("text")) ? Spell.Id : OutSelected;
					}
				}
			}
			for (int32 I = 0; I < 14; ++I)
			{
				FPersonalUISpell Spell;
				Spell.Id = ++Id;
				Spell.Name = FString::Printf(TEXT("Further Spell %d"), I + 1);
				Spell.School = 2;
				Spell.Level = 7;
				Spell.Order = uint32(Id);
				S.Spells.Add(Spell);
			}
			OutDetails.bKnown = true;
			for (const TSharedPtr<FJsonObject>& Row : Objects(Page, TEXT("stat_rows")))
			{
				const FString Label = Row->GetStringField(TEXT("label"));
				const FString Value = Row->GetArrayField(TEXT("values"))[0]->AsObject()->GetStringField(TEXT("text"));
				(Label == TEXT("School") ? OutDetails.School : Label == TEXT("Difficulty") ? OutDetails.Difficulty : Label == TEXT("Base Mana") ? OutDetails.BaseMana
					: Label == TEXT("Range") ? OutDetails.Range : OutDetails.Duration) = Value;
			}
			const TArray<FRefText> Paragraphs = RefTexts(Page, TEXT("paragraphs"), TEXT("text"));
			OutDetails.Description = Paragraphs.Num() > 0 ? Paragraphs[0].Text : FString();
			OutDetails.Ingredients = Paragraphs.Num() > 1 ? Paragraphs[1].Text : FString();
		}
		else
		{
			// Stage E2 1b: the ten listed components in their order, with the reference's held counts by name (the reference's
			// alphabetical order and its bar are examples).
			TMap<FString, int32> Held;
			for (const TSharedPtr<FJsonObject>& Row : Objects(Page, TEXT("table_rows")))
			{
				const TArray<TSharedPtr<FJsonValue>>& Cells = Row->GetArrayField(TEXT("cells"));
				Held.Add(Cells[0]->AsObject()->GetStringField(TEXT("text")), FCString::Atoi(*Cells[1]->AsObject()->GetStringField(TEXT("text")).Replace(TEXT(","), TEXT(""))));
			}
			int32 Wcid = 5000;
			for (const FString& Listed : PersonalUISpellsModel::ListedComponents())
			{
				FPersonalUIComponent C;
				C.Wcid = ++Wcid;
				C.Name = Listed;
				C.Held = Held.FindRef(Listed);
				C.Type = Listed.EndsWith(TEXT("Taper")) ? 6 : 1;
				C.IconDid = 0x06001000 + Wcid;
				S.Components.Add(C);
			}
		}
		return S;
	}
}

// 2026-11-28 (gvbz): the Spell Description box runs from under its heading to the bottom line at every text length; a longer text
// scrolls inside it (the icon and name, the rows, the description and the ingredients together), with a bar only when needed. At
// every step: a short text and a long one, the same rectangle; the bar only for the long one; its last line reached by scrolling.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISpellsDescriptionTest, "ACE.Personal.UI.Spells.Description",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISpellsDescriptionTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISpellsTests;
	FSpellsFixture F(TEXT("Description"));
	FPersonalUISpellsSnapshot S = MakeSnapshot();
	PersonalUISpells::SetSnapshotForTests(&S);
	const FPersonalUISpellDetails Short = F.Details.FindRef(12);
	FPersonalUISpellDetails Long = Short;
	for (int32 I = 0; I < 6; ++I)
	{
		Long.Description += TEXT(" Increases damage the target takes from acid, and from every other element the target has no ward against.");
	}
	// The details are read once per spell: the long text is Life Spell Seven's (12) at its own id (13, which has none).
	F.Details.Add(13, Long);
	auto RectIn = [](SPanel* Canvas, const TSharedPtr<SWidget>& W, int32 WidthPx)
	{
		FChildren* Children = Canvas ? Canvas->GetChildren() : nullptr;
		for (int32 I = 0; Children && W && I < Children->Num(); ++I)
		{
			if (&Children->GetChildAt(I).Get() == W.Get())
			{
				return static_cast<SPersonalUIPxCanvas*>(Canvas)->RectAtWidth(I, WidthPx);
			}
		}
		return FIntRect();
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUISpells::ForgetClosedWindows();
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		FIntRect Rects[2];
		for (int32 K = 0; K < 2; ++K)
		{
			const FString Id = Open(EPersonalUISpellsPage::Spellbook);
			const TSharedPtr<SPersonalUISpellsPage> P = PageOf(Id);
			if (!TestTrue(At + TEXT(": the page"), P.IsValid()))
			{
				return false;
			}
			P->GetSpellRow(K == 0 ? 12 : 13)->Click();
			P->SlatePrepass(1.f);
			const FString What = At + (K == 0 ? TEXT(", short text") : TEXT(", long text"));
			const TSharedPtr<SPersonalUIScrollBox> Box = P->GetDescriptionScroll();
			if (!TestTrue(What + TEXT(": the box scrolls its content"), Box.IsValid()))
			{
				continue;
			}
			SPanel* PageCanvas = P->GetCanvas().Get();
			const int32 PageW = P->GetCanvas()->GetSizePx().X;
			Rects[K] = RectIn(PageCanvas, P->GetInset(), PageW);
			TestEqual(What + TEXT(": the box ends on the bottom line"), Rects[K].Max.Y, P->GetCanvas()->GetSizePx().Y - PersonalUISizes::CssPx(16.f, Step));
			TestEqual(What + TEXT(": the scroll box is the box"), RectIn(PageCanvas, Box, PageW), Rects[K]);
			TestEqual(What + TEXT(": the bar only when the text is longer than the box"), Box->IsNeeded(), K == 1);
			// The last line: at the end of the scroll it is in view, 10 css px over the box's foot.
			Box->SetOffsetPx(Box->MaxOffsetPx());
			const int32 ContentH = Box->ViewPx() + int32(Box->MaxOffsetPx());
			const TSharedPtr<SWidget> Ing = P->GetIngredientsBox();
			SPanel* Content = Ing && Ing->GetParentWidget() ? static_cast<SPanel*>(Ing->GetParentWidget().Get()) : nullptr;
			const FIntRect IngRect = RectIn(Content, Ing, Rects[K].Width());
			const int32 Offset = int32(Box->GetOffsetPx());
			TestTrue(What + FString::Printf(TEXT(": the ingredients' last line reached (ends at %d, the view %d to %d, content %d)"), IngRect.Max.Y, Offset, Offset + Box->ViewPx(), ContentH),
				IngRect.Max.Y > 0 && IngRect.Max.Y <= Offset + Box->ViewPx() && (K == 0 || IngRect.Max.Y >= ContentH - PersonalUISizes::CssPx(10.f, Step) - 1));
			AddInfo(FString::Printf(TEXT("%s: box %dx%d, content %d px, bar %s"), *What, Rects[K].Width(), Rects[K].Height(), ContentH, Box->IsNeeded() ? TEXT("yes") : TEXT("no")));
			PersonalUIMenu::Close(Id, TEXT("test"));
			PersonalUISpells::ForgetClosedWindows();
		}
		TestEqual(At + TEXT(": the same rectangle for a short and a long text"), Rects[1], Rects[0]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISpellsPicturesTest, "ACE.Personal.UI.Spells.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISpellsPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISpellsTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FSpellsFixture F(TEXT("Pictures"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIControls::SetListInPlaceForTests(true);
	const FString Out = PictureDir() / TEXT("Spells");
	TSharedPtr<FJsonObject> Rects;
	{
		FString Text;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/spells_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			AddInfo(TEXT("The palette's references (-PersonalUITheme=, Reference/spells_rects.json) are not on this computer: pictures only."));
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
	// 2026-11-28: the spacing rule and the table head, per page and step.
	TArray<FString> SpacingLines = {TEXT("Picture | step | box | bottom | line")}, Heads = {TEXT("Table | step | the head's line | ground")};
	Summary.Add(TEXT("Picture | step | worst rect (px, piece) | pixels outside text, icons, the slots' insides and the scrollbar's handle: mean, share > 24 | sizes"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	struct FShot
	{
		const TCHAR* Name;
		EPersonalUISpellsPage Page;
	};
	const FShot Shots[] = {
		{TEXT("Spells_Spellbook"), EPersonalUISpellsPage::Spellbook},
		{TEXT("Spells_Components"), EPersonalUISpellsPage::Components},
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
			int32 Selected = 0;
			FPersonalUISpellDetails Details;
			FPersonalUISpellsSnapshot S = FromReference(Shot.Name, *Page100, Selected, Details);
			F.Details.Reset();
			if (Selected)
			{
				F.Details.Add(Selected, Details);
			}
			PersonalUISpells::SetSnapshotForTests(&S);
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUISpells::ForgetClosedWindows();
			for (int32 N = 1; N <= 4; ++N)
			{
				PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
			}
			const FString Id = PersonalUIMenu::OpenNew(Section(), int32(Shot.Page), FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
			Render(Root, Screen);
			TSharedPtr<SPersonalUISpellsPage> P = PageOf(Id);
			if (!TestTrue(At + TEXT(": the page ") + Shot.Name, P.IsValid()))
			{
				continue;
			}
			if (Selected && P->GetSpellRow(Selected))
			{
				P->GetSpellRow(Selected)->Click();
			}
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const FIntRect WindowRect = D.Rect(Id);
			const FIntPoint Origin = WindowRect.Min - FIntPoint(M, M);
			const FPicture Client = Crop(Picture, FIntRect(Origin, WindowRect.Max + FIntPoint(M, M)));
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Shot.Name);
			SavePng(Base + TEXT(".png"), Client);
			// Automation build 3 second changes: the Spellbook's menu with Examine first (its own picture; the page's picture is the one above).
			if (Shot.Page == EPersonalUISpellsPage::Spellbook && P->GetShownIds().Num())
			{
				const int32 MenuSpell = Selected && P->GetSpellRow(Selected) ? Selected : P->GetShownIds()[0];
				const FIntRect RowRect = RectOf(P->GetSpellRow(MenuSpell));
				P->OpenSpellMenu(MenuSpell, FVector2D(RowRect.Min + FIntPoint(Css(140.f, Step), RowRect.Height() / 2)));
				Render(Root, Screen);
				const FPicture MenuPicture = Render(Root, Screen);
				const TSharedPtr<SPersonalUIMenu> SpellMenu = P->GetMenu();
				if (TestTrue(At + TEXT(": the Spellbook's menu opens"), SpellMenu.IsValid()))
				{
					TestTrue(At + TEXT(": the Spellbook's menu: Examine, Add to Shortcut Menu, Remove from Spellbook"), SpellMenu->GetItems().Num() == 3 && SpellMenu->GetItems()[0].Text == TEXT("Examine")
						&& SpellMenu->GetItems()[1].Text == TEXT("Add to Shortcut Menu") && SpellMenu->GetItems()[2].Text == TEXT("Remove from Spellbook"));
					SavePng(PictureDir() / FString::Printf(TEXT("Auto3Fix2/%d/Auto3Fix2_Menu_Spellbook.png"), Step), Crop(MenuPicture, FIntRect(Origin, WindowRect.Max + FIntPoint(M, M))));
					// Examine closes the menu (the fixture's examine).
					SpellMenu->Pick(0);
					Render(Root, Screen);
				}
			}
			auto Local = [&Origin](const FIntRect& R) { return FIntRect(R.Min - Origin, R.Max - Origin); };
			auto Of = [&](const TSharedPtr<SWidget>& W) { return Local(RectOf(W)); };
			// Automation build 2: the Components page with its toggle on (a click on it), then off again; the state in a test file.
			if (Shot.Page == EPersonalUISpellsPage::Components)
			{
				PersonalUIBackpack::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUISpells/Auto2Toggle.json"));
				PersonalUIBackpack::OpenPacks().SetCharacter(PersonalUIBackpack::FOpenPacks::Key(TEXT("test"), TEXT("spells")));
				PersonalUIAuto::SetOn(PersonalUIBackpack::EAuto::BuyComponents, false);
				TestTrue(At + TEXT(": the toggle is available and off at first"), P->IsToggleAvailable() && !P->IsToggleOn());
				P->ClickToggleForTests();
				TestTrue(At + TEXT(": a click turns the toggle on"), P->IsToggleOn());
				Render(Root, Screen);
				const FPicture OnPicture = Render(Root, Screen);
				SavePng(Out / FString::Printf(TEXT("%d/Auto2_Components_ToggleOn.png"), Step), Crop(OnPicture, FIntRect(Origin, WindowRect.Max + FIntPoint(M, M))));
				const FIntRect T = RectOf(P->GetToggle()), L = RectOf(P->GetToggleLabel());
				const FIntRect Row(FIntPoint(T.Min.X - Css(12.f, Step), FMath::Min(T.Min.Y, L.Min.Y) - Css(12.f, Step)), FIntPoint(L.Max.X + Css(12.f, Step), FMath::Max(T.Max.Y, L.Max.Y) + Css(12.f, Step)));
				SavePng(Out / FString::Printf(TEXT("%d/Auto2_Components_Toggle_On.png"), Step), Crop(OnPicture, Row));
				SavePng(Out / FString::Printf(TEXT("%d/Auto2_Components_Toggle_Off.png"), Step), Crop(Picture, Row));
				TestEqual(At + TEXT(": the toggle's tooltip"), FString(SPersonalUISpellsPage::ToggleTipText()), FString(TEXT("Automatically Buy Spell Components")));
				P->ClickToggleForTests();
				TestFalse(At + TEXT(": a second click turns it off"), P->IsToggleOn());
				PersonalUIBackpack::SetSavePathForTests(FString());
			}
			// The made-up spells' and components' icons.
			TArray<FIntRect> MadeUp;
			for (const TSharedPtr<SPersonalUIListRow>& Row : P->GetSpellRows())
			{
				MadeUp.Add(Of(Row->GetIconBox()));
			}
			if (P->GetInsetIcon())
			{
				MadeUp.Add(Of(P->GetInsetIcon()));
			}
			for (const int32 Wcid : P->GetComponentIds())
			{
				const FIntRect R = Of(P->GetComponentSlot(Wcid));
				MadeUp.Add(FIntRect(R.Min + FIntPoint(Css(2.f, Step), Css(2.f, Step)), R.Max - FIntPoint(Css(2.f, Step), Css(2.f, Step))));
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
			auto CheckRight = [&](const FString& Piece, int32 ClientRight, double RefRight)
			{
				const double Diff = ClientRight - RefRight;
				const FString Text = FString::Printf(TEXT("%s: %s %s, the text's right end within 2 px (client %d, reference %.2f)"), *At, Shot.Name, *Piece, ClientRight, RefRight);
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
			// 2026-11-28 (gvbz): the spacing rule. The content area is the body less 16 css px on all four sides; a box that fills its
			// column ends exactly on the bottom line (the body's foot less 16 css px, rounded). Halves of the content area, 24 between.
			const FIntRect PageRect = Of(PersonalUIMenu::FindWidget(Id)->GetPage());
			const FPersonalUIPageArea PageArea = FPersonalUIPageArea::ForBodyPx(PageRect.Size(), Step);
			const int32 LinePx = PageRect.Height() - Css(16.f, Step);
			const float HalfW = (PageArea.Width() - 24.f) / 2.f, RightX = PageArea.Left() + HalfW + 24.f;
			auto OnLine = [&](const FString& What, const FIntRect& Box)
			{
				TestEqual(FString::Printf(TEXT("%s: %s: %s ends on the bottom line"), *At, Shot.Name, *What), Box.Max.Y - PageAt.Y, LinePx);
				SpacingLines.Add(FString::Printf(TEXT("%s | %d | %s | %d | %d"), Shot.Name, Step, *What, Box.Max.Y - PageAt.Y, LinePx));
			};
			if (Shot.Page == EPersonalUISpellsPage::Components)
			{
				// Equal halves; stage F side item 5: the box follows the spacing rule and ends on the bottom line (the eleven rows fit,
				// so no bar); the toggle's label on one line.
				const FIntRect Box = Of(P->GetScrollBox()), Heading = Of(P->GetHeadings()[0]);
				Rule(TEXT("Components: the left half"), Box.Width(), Css(16.f + HalfW, Step) - Css(16.f, Step));
				Rule(TEXT("Components: the right half"), Heading.Width(), Css(PageArea.Right(), Step) - Css(RightX, Step));
				TestFalse(At + TEXT(": Components: no bar"), P->GetScrollBox()->IsNeeded());
				OnLine(TEXT("Components: the list's box"), Box);
				TestTrue(At + TEXT(": Components: the last row inside the box"), Of(P->GetComponentRow(P->GetComponentIds().Last())).Max.Y <= Box.Max.Y);
				Rule(TEXT("Components: the toggle's label on one line"), Of(P->GetToggleLabel()).Height(), PersonalUIFonts::LineHeightPx(PersonalUIFonts::Body(), Step));
				// The head row's one look (2026-11-28): the 1 css px thin-line over the table's full width, no 2 px rule, the table's
				// ground behind it.
				const PersonalUIPageRuleCheck::FHeadLook Look = PersonalUIPageRuleCheck::Measure(Client, Of(P->GetTableHead()), PersonalUISizes::Px(PersonalUISizes::ESize::Outline, Step));
				TestEqual(At + TEXT(": Components: the head's line is thin-line over the table's full width"), Look.LineMisses, 0);
				TestTrue(At + TEXT(": Components: the head's line is 1 css px (no 2 px rule)"), Look.bOneLine);
				TestTrue(At + FString::Printf(TEXT(": Components: the head on the table's ground (%02x%02x%02x)"), Look.Ground.R, Look.Ground.G, Look.Ground.B),
					PersonalUIPageRuleCheck::Near(Look.Ground, PersonalUIPageRuleCheck::TableGround(), 3));
				Heads.Add(FString::Printf(TEXT("%s | %d | line %d of %d thin-line | one line %s | ground %02x%02x%02x"), Shot.Name, Step, Look.LineSamples - Look.LineMisses,
					Look.LineSamples, Look.bOneLine ? TEXT("yes") : TEXT("no"), Look.Ground.R, Look.Ground.G, Look.Ground.B));
			}
			else
			{
				// Spellbook: the list and the Spell Description box side by side, both on the bottom line.
				OnLine(TEXT("the spells' list"), Of(P->GetScrollBox()));
				OnLine(TEXT("the Spell Description box"), Of(P->GetInset()));
				Rule(TEXT("Spellbook: the left half"), Of(P->GetScrollBox()).Width(), Css(16.f + HalfW, Step) - Css(16.f, Step));
				Rule(TEXT("Spellbook: the box at the content area's right"), Of(P->GetInset()).Max.X - PageAt.X, Css(PageArea.Right(), Step));
			}
			const TArray<FRefRect> Boxes = RefRects(Ref, TEXT("scroll_boxes")), Bars = RefRects(Ref, TEXT("scrollbars"));
			FIntRect View;
			if (Boxes.Num() && TestTrue(At + TEXT(": the scroll box"), P->GetScrollBox().IsValid()))
			{
				View = Of(P->GetScrollBox());
				Check(TEXT("scroll box"), View, Boxes[0]);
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
			auto InView = [&View](const FIntRect& C) { return View.Contains(C.Min) && View.Contains(C.Max - FIntPoint(1, 1)); };
			const TArray<FRefRect> Insets = RefRects(Ref, TEXT("insets"));
			if (Insets.Num())
			{
				Check(TEXT("inset"), Of(P->GetInset()), Insets[0]);
			}
			for (const FRefText& H : RefTexts(Ref, TEXT("headings"), TEXT("text")))
			{
				const int32 I = P->GetHeadingTexts().IndexOfByKey(H.Text);
				if (Shot.Page == EPersonalUISpellsPage::Components && I == INDEX_NONE)
				{
					// Stage E3 1b: the reference's group headings are examples (the page has none).
					continue;
				}
				if (TestTrue(At + TEXT(": a heading ") + H.Text, P->GetHeadings().IsValidIndex(I)))
				{
					Check(TEXT("heading ") + H.Text, Of(P->GetHeadings()[I]), H.Rect);
				}
			}
			// Spellbook: the rows in view and their icons, the check boxes, the box's icon, rows and paragraphs.
			const TArray<FRefText> ListRows = RefTexts(Ref, TEXT("list_rows"), TEXT("text"));
			for (int32 I = 0; I < ListRows.Num() && I < P->GetSpellRows().Num(); ++I)
			{
				const FIntRect C = Of(P->GetSpellRows()[I]);
				if (InView(C))
				{
					Check(TEXT("row ") + ListRows[I].Text, C, ListRows[I].Rect);
				}
			}
			const TArray<FRefRect> RowIcons = RefRects(Ref, TEXT("row_icons"));
			for (int32 I = 0; I < RowIcons.Num() && I < P->GetSpellRows().Num(); ++I)
			{
				Check(FString::Printf(TEXT("row icon %d"), I + 1), Of(P->GetSpellRows()[I]->GetIconBox()), RowIcons[I]);
			}
			int32 CheckIndex = 0;
			for (const TSharedPtr<FJsonObject>& C : Objects(Ref, TEXT("checks")))
			{
				FRefRect Box = RectField(C, TEXT("box"));
				// Long check fixes (plan 46): Item and War (the second column of Schools) on the Levels grid's second column: the school
				// columns were half the column less 16 apart, the Levels grid's a quarter less 48 (100 css px nearer at 100%).
				const FString CheckText = C->GetStringField(TEXT("text"));
				if (CheckText == TEXT("Item") || CheckText == TEXT("War"))
				{
					const float Inner = 408.f - 24.f;
					Box.X -= PersonalUISizes::CssPx((Inner - 16.f) / 2.f - (Inner - 48.f) / 4.f, Step);
				}
				if (C->GetBoolField(TEXT("toggle")))
				{
					Check(TEXT("toggle"), Of(P->GetToggle()), Box);
					continue;
				}
				const TArray<TSharedPtr<SPersonalUICheck>>& Checks = CheckIndex < 5 ? P->GetSchoolChecks() : P->GetLevelChecks();
				const int32 I = CheckIndex < 5 ? CheckIndex : CheckIndex - 5;
				++CheckIndex;
				if (TestTrue(At + TEXT(": a check box ") + C->GetStringField(TEXT("text")), Checks.IsValidIndex(I)))
				{
					const FIntRect W = Of(Checks[I]);
					const int32 Control = PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step);
					Check(TEXT("check box ") + C->GetStringField(TEXT("text")), FIntRect(W.Min.X, W.Min.Y + (W.Height() - Control) / 2, W.Min.X + Control, W.Min.Y + (W.Height() + Control) / 2), Box);
					TestEqual(At + TEXT(": checked as the reference: ") + C->GetStringField(TEXT("text")), Checks[I]->IsChecked(), C->GetBoolField(TEXT("checked")));
				}
			}
			const TArray<FRefRect> InsetIcon = RefRects(Ref, TEXT("inset_icon"));
			if (InsetIcon.Num())
			{
				Check(TEXT("the box's icon"), Of(P->GetInsetIcon()), InsetIcon[0]);
			}
			const TArray<TSharedPtr<FJsonObject>> StatRows = Objects(Ref, TEXT("stat_rows"));
			for (int32 I = 0; I < StatRows.Num() && I < P->GetInsetRows().Num(); ++I)
			{
				const FString Label = StatRows[I]->GetStringField(TEXT("label"));
				Check(TEXT("the box's row ") + Label, Of(P->GetInsetRows()[I]), RectField(StatRows[I], TEXT("rect")));
				const FRefRect V = RectField(StatRows[I]->GetArrayField(TEXT("values"))[0]->AsObject(), TEXT("rect"));
				CheckRight(TEXT("value ") + Label, Of(P->GetInsetRows()[I]->GetValueBox()).Max.X, V.X + V.W);
			}
			const TArray<FRefText> Paragraphs = RefTexts(Ref, TEXT("paragraphs"), TEXT("text"));
			if (Paragraphs.Num() > 0)
			{
				Check(TEXT("the description"), Of(P->GetDescriptionBox()), Paragraphs[0].Rect);
			}
			if (Paragraphs.Num() > 1)
			{
				Check(TEXT("the ingredients"), Of(P->GetIngredientsBox()), Paragraphs[1].Rect);
			}
			// Components: the head, the rows in view with their slots and Keep fields, the toggle (above).
			const TArray<FRefText> Head = RefTexts(Ref, TEXT("table_head"), TEXT("text"));
			if (Head.Num() == 3)
			{
				Check(TEXT("the table's head"), Of(P->GetTableHead()), FRefRect{Head[0].Rect.X, Head[0].Rect.Y, Head[2].Rect.X + Head[2].Rect.W - Head[0].Rect.X, Head[0].Rect.H});
				CheckRight(TEXT("head Held"), Of(P->GetHeadBoxes()[1]).Max.X, Head[1].Rect.X + Head[1].Rect.W - Css(8.f, Step));
				CheckRight(TEXT("head Keep"), Of(P->GetHeadBoxes()[2]).Max.X, Head[2].Rect.X + Head[2].Rect.W - Css(8.f, Step));
			}
			const TArray<TSharedPtr<FJsonObject>> TableRows = Objects(Ref, TEXT("table_rows"));
			const TArray<TSharedPtr<FJsonObject>> Inputs = Objects(Ref, TEXT("inputs"));
			// Stage E3 1b: the rows follow each other right under the head's rule (the reference's headings and the rows' places under
			// them are examples): each row's size, columns and pieces against the reference's row, its place from the rule.
			const double RuleFoot = Head.Num() ? Head[0].Rect.Y + Head[0].Rect.H : 0.0;
			auto Placed = [&](const FRefRect& R, double RowRefY, int32 Row) { return FRefRect{R.X, RuleFoot + double(Css(46.f * Row, Step)) + (R.Y - RowRefY), R.W, R.H}; };
			for (int32 I = 0; I < TableRows.Num() && I < P->GetComponentIds().Num(); ++I)
			{
				const int32 Wcid = P->GetComponentIds()[I];
				const FIntRect C = Of(P->GetComponentRow(Wcid));
				if (!InView(C))
				{
					continue;
				}
				const FRefRect RowRef = RectField(TableRows[I], TEXT("rect"));
				const FString Label = FString::FromInt(I + 1);
				Check(TEXT("table row ") + Label, C, Placed(RowRef, RowRef.Y, I));
				Check(TEXT("slot ") + Label, Of(P->GetComponentSlot(Wcid)), Placed(RectField(TableRows[I], TEXT("slot")), RowRef.Y, I));
				if (Inputs.IsValidIndex(I))
				{
					Check(TEXT("Keep ") + Label, Of(P->GetKeepField(Wcid)), Placed(RectField(Inputs[I], TEXT("rect")), RowRef.Y, I));
				}
			}

			// Pixels: text, icons, the slots' insides and the scrollbar's handle left out (examples, or drawn by another font engine).
			TArray<FIntRect> Skip;
			auto SkipWidget = [&](const TSharedPtr<SWidget>& W, int32 Grow) { if (W) { const FIntRect R = Of(W); Skip.Add(FIntRect(R.Min - FIntPoint(Grow, Grow), R.Max + FIntPoint(Grow, Grow))); } };
			auto SkipRef = [&](const FRefRect& R, int32 Grow) { Skip.Add(FIntRect(FMath::FloorToInt(R.X) - Grow, FMath::FloorToInt(R.Y) - Grow, FMath::CeilToInt(R.X + R.W) + Grow, FMath::CeilToInt(R.Y + R.H) + Grow)); };
			for (int32 I = 0; I < P->GetSpellRows().Num(); ++I)
			{
				const FIntRect R = Of(P->GetSpellRows()[I]);
				if (I >= ListRows.Num())
				{
					// The made-up spells after the reference's (the reference shows its list's end there): left out.
					Skip.Add(R);
					continue;
				}
				// The name and the icon (the icon reaches into the row's foot line).
				Skip.Add(FIntRect(R.Min.X + Css(4.f, Step), R.Min.Y + Css(2.f, Step), R.Min.X + Css(300.f, Step), R.Max.Y - Css(3.f, Step)));
				Skip.Add(FIntRect(R.Min.X + Css(6.f, Step), R.Min.Y, R.Min.X + Css(38.f, Step), R.Max.Y + 1));
			}
			for (const TSharedPtr<SPersonalUICheck>& C : P->GetSchoolChecks())
			{
				const FIntRect W = Of(C);
				Skip.Add(FIntRect(W.Min.X + PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step) + 2, W.Min.Y - 3, W.Max.X + 3, W.Max.Y + 3));
			}
			for (const TSharedPtr<SPersonalUICheck>& C : P->GetLevelChecks())
			{
				const FIntRect W = Of(C);
				Skip.Add(FIntRect(W.Min.X + PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step) + 2, W.Min.Y - 3, W.Max.X + 3, W.Max.Y + 3));
			}
			for (const TSharedPtr<FJsonObject>& C : Objects(Ref, TEXT("checks")))
			{
				// The reference's labels (they start after the box).
				const FRefRect R = RectField(C, TEXT("rect")), Box = RectField(C, TEXT("box"));
				SkipRef(FRefRect{Box.X + Box.W + 2, R.Y, R.X + R.W - (Box.X + Box.W + 2), R.H}, 3);
			}
			for (int32 I = 0; I < P->GetHeadings().Num(); ++I)
			{
				const FIntRect H = Of(P->GetHeadings()[I]);
				Skip.Add(FIntRect(H.Min - FIntPoint(2, 3), FIntPoint(H.Min.X + Css(24.f, Step) + PersonalUIFonts::WidthPx(P->GetHeadingTexts()[I], PersonalUIFonts::Section(), Step) + 6, H.Max.Y + 3)));
			}
			for (const TSharedPtr<SPersonalUICharacterRow>& Row : P->GetInsetRows())
			{
				SkipWidget(Row->GetLabelBox(), 3);
				SkipWidget(Row->GetValueBox(), 3);
			}
			for (const TSharedPtr<FJsonObject>& Row : StatRows)
			{
				const FRefRect R = RectField(Row, TEXT("rect"));
				SkipRef(FRefRect{R.X, R.Y + 1, Css(140.f, Step) * 1.0, R.H - 2}, 1);
				SkipRef(RectField(Row->GetArrayField(TEXT("values"))[0]->AsObject(), TEXT("rect")), 3);
			}
			for (const FRefText& T : Paragraphs)
			{
				SkipRef(T.Rect, 4);
			}
			for (const FRefText& T : RefTexts(Ref, TEXT("other_text"), TEXT("text")))
			{
				SkipRef(T.Rect, 4);
			}
			for (const TSharedPtr<SWidget>& W : {P->GetInsetName(), P->GetDescriptionBox(), P->GetIngredientsBox(), P->GetInsetIcon(), P->GetToggleLabel()})
			{
				SkipWidget(W, 4);
			}
			for (const FRefRect& R : RowIcons)
			{
				SkipRef(R, 2);
			}
			for (const FRefRect& R : InsetIcon)
			{
				SkipRef(R, 2);
			}
			for (const TSharedPtr<SWidget>& W : P->GetHeadBoxes())
			{
				SkipWidget(W, 4);
			}
			for (const FRefText& T : Head)
			{
				SkipRef(FRefRect{T.Rect.X + Css(4.f, Step), T.Rect.Y + Css(2.f, Step), T.Rect.W - Css(8.f, Step), T.Rect.H - Css(6.f, Step)}, 1);
			}
			for (const int32 Wcid : P->GetComponentIds())
			{
				SkipWidget(P->GetComponentName(Wcid), 3);
				SkipWidget(P->GetComponentHeld(Wcid), 3);
				// The slot's inside (the icon) and the field's text.
				const FIntRect Slot = Of(P->GetComponentSlot(Wcid));
				Skip.Add(FIntRect(Slot.Min + FIntPoint(Css(2.f, Step), Css(2.f, Step)), Slot.Max - FIntPoint(Css(2.f, Step), Css(2.f, Step))));
				if (const TSharedPtr<SPersonalUITextInput> Field = P->GetKeepField(Wcid))
				{
					const FIntRect R = Of(Field);
					Skip.Add(FIntRect(R.Min + FIntPoint(Css(4.f, Step), Css(4.f, Step)), R.Max - FIntPoint(Css(4.f, Step), Css(4.f, Step))));
				}
			}
			if (Shot.Page == EPersonalUISpellsPage::Components && Boxes.Num() && Bars.Num())
			{
				// The table's body (its rows' places are examples in the reference): compared row by row below.
				SkipRef(FRefRect{Boxes[0].X, RuleFoot, Bars[0].X - Boxes[0].X, Boxes[0].Y + Boxes[0].H - RuleFoot}, 0);
			}
			for (const TSharedPtr<FJsonObject>& Row : TableRows)
			{
				const TArray<TSharedPtr<FJsonValue>>& Cells = Row->GetArrayField(TEXT("cells"));
				const FRefRect Slot = RectField(Row, TEXT("slot")), Name = RectField(Cells[0]->AsObject(), TEXT("rect")), Held = RectField(Cells[1]->AsObject(), TEXT("rect"));
				SkipRef(FRefRect{Slot.X + 2, Slot.Y + 2, Slot.W - 4, Slot.H - 4}, 0);
				SkipRef(FRefRect{Slot.X + Slot.W + Css(6.f, Step), Name.Y + 2, Name.W - Slot.W - Css(16.f, Step), Name.H - 4}, 1);
				SkipRef(FRefRect{Held.X + 4, Held.Y + 4, Held.W - 8, Held.H - 8}, 1);
			}
			for (const TSharedPtr<FJsonObject>& In : Inputs)
			{
				const FRefRect R = RectField(In, TEXT("rect"));
				SkipRef(FRefRect{R.X + 4, R.Y + 4, R.W - 8, R.H - 8}, 0);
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
			if (Shot.Page == EPersonalUISpellsPage::Components)
			{
				// Stage E3 1b: each row's pieces (the ground, the slot's bevel, the Keep field's frame) against the reference's row at its
				// own place, outside the icon, the name, the held count and the field's text.
				double RSum = 0;
				int64 RCount = 0, ROver = 0;
				for (int32 I = 0; I < TableRows.Num() && I < P->GetComponentIds().Num(); ++I)
				{
					const int32 Wcid = P->GetComponentIds()[I];
					const FIntRect C = Of(P->GetComponentRow(Wcid));
					const FRefRect RowRef = RectField(TableRows[I], TEXT("rect"));
					// At 80 and 120 the reference is the client's own picture: the row at the same place.
					const FIntPoint Shift = PersonalUIWholePicture::Compared(Step) ? FIntPoint::ZeroValue : FIntPoint(FMath::RoundToInt(RowRef.X) - C.Min.X, FMath::RoundToInt(RowRef.Y) - C.Min.Y);
					const FIntRect Slot = Of(P->GetComponentSlot(Wcid)), Name = Of(P->GetComponentName(Wcid)), HeldBox = Of(P->GetComponentHeld(Wcid));
					const FIntRect Field = P->GetKeepField(Wcid) ? Of(P->GetKeepField(Wcid)) : FIntRect();
					const TArray<FIntRect> Left = {FIntRect(Slot.Min + FIntPoint(Css(2.f, Step), Css(2.f, Step)), Slot.Max - FIntPoint(Css(2.f, Step), Css(2.f, Step))),
						FIntRect(Name.Min - FIntPoint(3, 3), FIntPoint(Name.Min.X + Css(200.f, Step), Name.Max.Y + 3)), FIntRect(HeldBox.Min - FIntPoint(Css(60.f, Step), 3), HeldBox.Max + FIntPoint(3, 3)),
						FIntRect(Field.Min + FIntPoint(Css(4.f, Step), Css(4.f, Step)), Field.Max - FIntPoint(Css(4.f, Step), Css(4.f, Step)))};
					for (int32 Y = C.Min.Y; Y < C.Max.Y; ++Y)
					{
						for (int32 X = C.Min.X; X < C.Max.X; ++X)
						{
							const FIntPoint Pt(X, Y);
							if (Left.ContainsByPredicate([&Pt](const FIntRect& R) { return R.Contains(Pt); }))
							{
								continue;
							}
							const FColor A = Client.At(X, Y), B = Reference.At(X + Shift.X, Y + Shift.Y);
							const int32 DR = FMath::Abs(A.R - B.R), DG = FMath::Abs(A.G - B.G), DB = FMath::Abs(A.B - B.B);
							RSum += (DR + DG + DB) / 3.0;
							++RCount;
							ROver += FMath::Max3(DR, DG, DB) > 24 ? 1 : 0;
						}
					}
				}
				const double RMean = RCount ? RSum / RCount : 0.0, RShare = RCount ? double(ROver) / RCount : 0.0;
				Summary.Add(FString::Printf(TEXT("%s rows' pieces (each row against the reference's row) | %d | | %.2f, %.2f%%"), Shot.Name, Step, RMean, RShare * 100.0));
				TestTrue(FString::Printf(TEXT("%s: the rows' pieces match the reference's rows (mean %.2f, share > 24 %.2f%%)"), *At, RMean, RShare * 100.0), RMean <= 1.5 && RShare <= 0.01);
			}
		}

		// Text centering (the theme's rule: single-line text on its capitals, within 0.6 px): the check boxes' labels, the list rows'
		// names, the table's head, the components' names (on their slot) and the Keep fields.
		{
			SPersonalUISpellsPage::SetLabelsForTests(TEXT("HHHH"));
			ON_SCOPE_EXIT { SPersonalUISpellsPage::SetLabelsForTests(FString()); };
			FPersonalUISpellsSnapshot Caps;
			Caps.bValid = true;
			for (int32 I = 0; I < 3; ++I)
			{
				FPersonalUISpell Spell;
				Spell.Id = 500 + I;
				Spell.Name = TEXT("HHHH");
				Spell.School = 2;
				Spell.Level = 7;
				Caps.Spells.Add(Spell);
				FPersonalUIComponent C;
				C.Wcid = 600 + I;
				C.Name = TEXT("HHHH");
				C.Type = 1;
				Caps.Components.Add(C);
			}
			PersonalUISpells::SetSnapshotForTests(&Caps);
			for (const EPersonalUISpellsPage Which : {EPersonalUISpellsPage::Spellbook, EPersonalUISpellsPage::Components})
			{
				PersonalUIMenu::CloseAll(TEXT("test"));
				PersonalUISpells::ForgetClosedWindows();
				const FString Id = PersonalUIMenu::OpenNew(Section(), int32(Which), FString(), TEXT("test"));
				D.MoveTo(Id, FIntPoint(Css(100.f, Step), Css(150.f, Step)));
				Render(Root, Screen);
				const TSharedPtr<SPersonalUISpellsPage> P = PageOf(Id);
				if (!P)
				{
					continue;
				}
				if (Which == EPersonalUISpellsPage::Components)
				{
					for (const int32 Wcid : P->GetComponentIds())
					{
						P->GetKeepField(Wcid)->SetText(FText::FromString(TEXT("HHHH")));
					}
				}
				Render(Root, Screen);
				const FPicture Pic = Render(Root, Screen);
				auto Measure = [&](const TCHAR* Name, const FIntRect& Area, double Middle)
				{
					const FCaps C = MeasureCaps(Pic, Area);
					const double Off = C.Middle() - Middle;
					TestTrue(FString::Printf(TEXT("%s: %s on its capitals (off %+.2f px)"), *At, Name, Off), C.bFound && FMath::Abs(Off) <= 0.6);
					Centering.Add(FString::Printf(TEXT("%s | %d | capitals off %+.2f px"), Name, Step, Off));
				};
				if (Which == EPersonalUISpellsPage::Spellbook)
				{
					// A check box's label: on the box's row (the label's line box is the row).
					const TSharedPtr<SPersonalUICheck> Check = P->GetSchoolChecks()[0];
					const FIntRect W = RectOf(Check);
					const int32 Control = PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step);
					Measure(TEXT("Check box label"), FIntRect(W.Min.X + Control + 2, W.Min.Y - 2, W.Max.X + 2, W.Max.Y + 2), W.Min.Y + W.Height() / 2.0);
					// A list row's name: on the row's inside as its piece draws it.
					const TSharedPtr<SPersonalUISpellRow> Row = P->GetSpellRows()[1];
					const FIntRect R = RectOf(Row);
					const PersonalUIFrame::FSpan Inside = SPersonalUIListRow::InsidePx(Step);
					const FIntRect T = RectOf(Row->GetTextBox());
					Measure(TEXT("List row name"), FIntRect(T.Min.X - 2, R.Min.Y + 1, T.Max.X + 2, R.Max.Y - 1), R.Min.Y + (Inside.Top + Inside.Bottom) / 2.0);
				}
				else
				{
					// The head's texts: on the head's line box (its middle is the row's, the rule below it).
					const FIntRect H = RectOf(P->GetTableHead());
					const double Middle = H.Min.Y + Css(4.f, Step) + (Css(4.f + float(PersonalUISizes::TextLineCss), Step) - Css(4.f, Step)) / 2.0;
					const TCHAR* Names[] = {TEXT("Table head (Component)"), TEXT("Table head (Held)"), TEXT("Table head (Keep)")};
					for (int32 I = 0; I < 3; ++I)
					{
						const FIntRect B = RectOf(P->GetHeadBoxes()[I]);
						Measure(Names[I], FIntRect(B.Min.X - 2, H.Min.Y + 1, B.Max.X + 2, H.Max.Y - Css(2.f, Step)), Middle);
					}
					// A component's name: on its slot.
					const int32 Wcid = P->GetComponentIds()[0];
					const FIntRect Slot = RectOf(P->GetComponentSlot(Wcid)), Name = RectOf(P->GetComponentName(Wcid));
					Measure(TEXT("Component name (on its slot)"), FIntRect(Name.Min.X - 2, Slot.Min.Y, Name.Min.X + Css(120.f, Step), Slot.Max.Y), Slot.Min.Y + Slot.Height() / 2.0);
					// The Keep field's text: inside its frame as drawn.
					const TSharedPtr<SPersonalUITextInput> Field = P->GetKeepField(Wcid);
					const FIntRect R = RectOf(Field);
					const PersonalUIFrame::FSpan Inside = SPersonalUITextInput::FieldInsidePx(R.Height(), 26.f, Step);
					Measure(TEXT("Keep field"), FIntRect(R.Min.X + Css(3.f, Step), R.Min.Y + 1, R.Max.X - Css(3.f, Step), R.Max.Y - 1), R.Min.Y + (Inside.Top + Inside.Bottom) / 2.0);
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
	All.Add(TEXT("Table head (2026-11-28)"));
	All.Append(Heads);
	FFileHelper::SaveStringArrayToFile(All, *(Out / TEXT("Summary.txt")));
	return true;
}

// Long check fixes (plan 46, 2026-12-10): the Spellbook's two more filter groups. The rule on made-up spells, then every spell of the
// DAT's spell table: its groups written to Saved/Automation/PersonalUI/Spells/SpellGroups.csv (id, name, school, flags, target
// type, duration, groups), with known spells checked.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISpellsGroupsTest, "ACE.Personal.UI.Spells.Groups",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISpellsGroupsTest::RunTest(const FString& Parameters)
{
	namespace M = PersonalUISpellsModel;
	TestEqual(TEXT("self targeted, beneficial: Self, Beneficial"), M::KindsOf(0x4 | 0x8, 0, 1800.0), uint8(M::KindSelf | M::KindBeneficial));
	// The boxes are kept in the character's own section of UIHud.json (a name the file keeps).
	TestTrue(TEXT("the Spellbook section is one the character's file keeps"), PersonalUIHud::CharacterSections().Contains(FString(TEXT("Spellbook"))));
	TestEqual(TEXT("on a target, beneficial: Other, Beneficial"), M::KindsOf(0x4, 0x10, 1800.0), uint8(M::KindOther | M::KindBeneficial));
	TestEqual(TEXT("an enchantment on a target, not beneficial: Other, Harmful"), M::KindsOf(0x1, 0x10, 60.0), uint8(M::KindOther | M::KindHarmful));
	TestEqual(TEXT("a war projectile: Other only"), M::KindsOf(0x1 | 0x100, 0x10, 0.0), uint8(M::KindOther));
	TestEqual(TEXT("untargeted, not an enchantment (a recall): neither group"), M::KindsOf(0, 0, 0.0), uint8(0));
	// Package check (gvbz, 2026-12-12): a bane is cast on the character's own armor: Self too, and still Other.
	TestEqual(TEXT("a bane: Self, Other, Beneficial"), M::KindsOf(0x4, 0x6, 1800.0, 3), uint8(M::KindSelf | M::KindOther | M::KindBeneficial));
	TestEqual(TEXT("a lure on armor (harmful): Other, Harmful"), M::KindsOf(0x0, 0x6, 1800.0, 3), uint8(M::KindOther | M::KindHarmful));
	TestEqual(TEXT("a beneficial item spell on a creature: Other"), M::KindsOf(0x4, 0x10, 1800.0, 3), uint8(M::KindOther | M::KindBeneficial));
	TestEqual(TEXT("another school's spell on a weapon: Other"), M::KindsOf(0x4, 0x101, 1800.0, 4), uint8(M::KindOther | M::KindBeneficial));
	// The filters: a group with no box checked does not filter; inside a group the boxes add up; the groups narrow each other.
	FPersonalUISpell Self, Other, Bolt;
	Self.School = 4; Self.Level = 1; Self.Kinds = M::KindSelf | M::KindBeneficial;
	Other.School = 4; Other.Level = 1; Other.Kinds = M::KindOther | M::KindHarmful;
	Bolt.School = 1; Bolt.Level = 1; Bolt.Kinds = M::KindOther;
	const uint32 All = 0x3FFFu;
	TestTrue(TEXT("no group box: every spell"), M::Passes(Self, All, 0) && M::Passes(Other, All, 0) && M::Passes(Bolt, All, 0));
	TestTrue(TEXT("Self: only self spells"), M::Passes(Self, All, M::KindSelf) && !M::Passes(Other, All, M::KindSelf) && !M::Passes(Bolt, All, M::KindSelf));
	TestTrue(TEXT("Self and Other add up"), M::Passes(Self, All, M::KindSelf | M::KindOther) && M::Passes(Other, All, M::KindSelf | M::KindOther) && M::Passes(Bolt, All, M::KindSelf | M::KindOther));
	TestTrue(TEXT("Other and Harmful narrow each other"), !M::Passes(Self, All, M::KindOther | M::KindHarmful) && M::Passes(Other, All, M::KindOther | M::KindHarmful) && !M::Passes(Bolt, All, M::KindOther | M::KindHarmful));
	TestTrue(TEXT("and the schools: Other with War only"), M::Passes(Bolt, M::WithSchool(M::WithSchool(All, 4, false), 2, false), M::KindOther)
		&& !M::Passes(Other, M::WithSchool(All, 4, false), M::KindOther));

	// The DAT's spell table.
	auto* GI = NewObject<UGameInstance>();
	auto* Dat = NewObject<UACEDatSubsystem>(GI);
	if (!TestTrue(TEXT("Retail DAT files"), Dat->LoadDatDirectory(ACETestDatDirectory())))
	{
		return false;
	}
	TArray<FString> Lines = {TEXT("id,name,school,flags,targettype,duration,groups")};
	TMap<FString, uint8> ByName;
	int32 Count = 0, Counts[4] = {0, 0, 0, 0};
	// Package check: the table's spells with the groups before and after, for the comparison under the loop.
	struct FBoth { FPersonalUISpell Before, After; };
	TArray<FBoth> Both;
	TArray<FString> Added;
	for (uint32 Id = 1; Id <= 10000; ++Id)
	{
		FString Name;
		uint32 Icon = 0, School = 0, Power = 0, Category = 0, Flags = 0, TargetFlags = 0, TargetType = 0;
		double Duration = 0.0;
		if (!Dat->TryGetSpellInfo(Id, Name, Icon) || Name.IsEmpty() || !Dat->TryGetPluginSpellInfo(Id, School, Power, Category, Flags, Duration))
		{
			continue;
		}
		Dat->TryGetSpellTargeting(Id, TargetFlags, TargetType);
		const uint8 Kinds = M::KindsOf(Flags, TargetType, Duration, School);
		{
			FBoth B;
			uint32 BookSchool = 0, Level = 0;
			Dat->TryGetSpellSchoolAndLevel(Id, BookSchool, Level);
			B.Before.Id = int32(Id);
			B.Before.Name = Name;
			B.Before.School = int32(BookSchool);
			B.Before.Level = int32(Level);
			// The groups as they were: without the school no item spell gets Self.
			B.Before.Kinds = M::KindsOf(Flags, TargetType, Duration);
			B.After = B.Before;
			B.After.Kinds = Kinds;
			if (B.After.Kinds != B.Before.Kinds)
			{
				Added.Add(FString::Printf(TEXT("%u,\"%s\",%u,0x%X,0x%X"), Id, *Name.Replace(TEXT("\""), TEXT("'")), Level, Flags, TargetType));
				TestTrue(FString::Printf(TEXT("%s: only Self is added"), *Name), B.After.Kinds == (B.Before.Kinds | M::KindSelf) && School == 3);
			}
			Both.Add(B);
		}
		ByName.Add(Name, Kinds);
		++Count;
		for (int32 B = 0; B < 4; ++B)
		{
			Counts[B] += (Kinds >> B) & 1;
		}
		FString Groups;
		for (const uint8 K : M::KindsInPageOrder())
		{
			Groups += (Kinds & K) ? M::KindLabel(K) + TEXT(" ") : FString();
		}
		Lines.Add(FString::Printf(TEXT("%u,\"%s\",%u,0x%X,0x%X,%.0f,%s"), Id, *Name.Replace(TEXT("\""), TEXT("'")), School, Flags, TargetType, Duration, *Groups.TrimEnd()));
	}
	const FString Out = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI/Spells/SpellGroups.csv");
	FFileHelper::SaveStringArrayToFile(Lines, *Out);
	AddInfo(FString::Printf(TEXT("%d spells: Self %d, Other %d, Harmful %d, Beneficial %d; written to %s"), Count, Counts[0], Counts[1], Counts[2], Counts[3], *Out));
	TestTrue(TEXT("the spell table read (over 5000 spells)"), Count > 5000);
	auto Is = [&](const TCHAR* Name, uint8 Want)
	{
		const uint8* Found = ByName.Find(Name);
		TestTrue(FString::Printf(TEXT("%s: %s"), Name, Found ? *FString::Printf(TEXT("groups 0x%X, wanted 0x%X"), *Found, Want) : TEXT("not in the table")), Found && *Found == Want);
	};
	Is(TEXT("Strength Self I"), M::KindSelf | M::KindBeneficial);
	Is(TEXT("Strength Other I"), M::KindOther | M::KindBeneficial);
	Is(TEXT("Weakness Other I"), M::KindOther | M::KindHarmful);
	Is(TEXT("Flame Bolt I"), M::KindOther);
	for (const TCHAR* Bane : {TEXT("Impenetrability I"), TEXT("Blade Bane I"), TEXT("Piercing Bane VI"), TEXT("Bludgeon Bane I"), TEXT("Flame Bane I"), TEXT("Frost Bane I"), TEXT("Acid Bane I"),
		TEXT("Lightning Bane I"), TEXT("Incantation of Blade Bane"), TEXT("Incantation of Impenetrability")})
	{
		Is(Bane, M::KindSelf | M::KindOther | M::KindBeneficial);
	}
	Is(TEXT("Aura of Blood Drinker Self I"), M::KindSelf | M::KindBeneficial);

	// Package check: every filter combination (the 32 schools, each level alone, all and none, the 16 group combinations), before and after:
	// no spell is lost; a spell appears only with Self checked and Other not.
	const FString AddedFile = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI/Spells/SelfAdded.csv");
	FFileHelper::SaveStringArrayToFile(Added, *AddedFile);
	int32 Combos = 0, Lost = 0, WrongGain = 0, Gained = 0;
	for (uint32 Schools = 0; Schools < 32; ++Schools)
	{
		for (int32 L = 0; L < 10; ++L)
		{
			uint32 Filters = 0;
			for (int32 S = 1; S <= 5; ++S)
			{
				Filters = M::WithSchool(Filters, S, (Schools >> (S - 1)) & 1);
			}
			for (int32 N = 1; N <= 8; ++N)
			{
				Filters = M::WithLevel(Filters, N, L == 9 || L == N);
			}
			for (uint8 Kinds = 0; Kinds < 16; ++Kinds)
			{
				++Combos;
				for (const FBoth& B : Both)
				{
					const bool bBefore = M::Passes(B.Before, Filters, Kinds), bAfter = M::Passes(B.After, Filters, Kinds);
					Lost += bBefore && !bAfter ? 1 : 0;
					const bool bGain = bAfter && !bBefore;
					Gained += bGain ? 1 : 0;
					WrongGain += bGain && !((Kinds & M::KindSelf) && !(Kinds & M::KindOther) && B.Before.School == 3) ? 1 : 0;
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d filter combinations over %d spells: %d lost, %d gained; %d spells with Self added, written to %s"), Combos, Both.Num(), Lost, Gained, Added.Num(), *AddedFile));
	TestEqual(TEXT("no spell that showed before is lost in any combination"), Lost, 0);
	TestEqual(TEXT("a spell appears only with Self and without Other, and only an item spell"), WrongGain, 0);
	TestTrue(TEXT("the banes are among the spells that appear"), Added.Num() >= 56 && Gained > 0);
	// The component table: Prismatic Taper is a taper (type 6), so its Keep goes to 40,000; no other row's does.
	for (const FACESpellComponentInfo& C : Dat->GetSpellComponents())
	{
		if (M::ListedComponents().Contains(C.Name))
		{
			TestEqual(C.Name + TEXT(": its largest Keep"), M::KeepLimit(int32(C.Type)), C.Name == TEXT("Prismatic Taper") ? 40000 : 5000);
		}
	}
	return true;
}

#endif
