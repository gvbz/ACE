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
#include "ACESession.h"
#include "ACETypes.h"
#include "UI/ACEAppraisalFormatting.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUILoot.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerQuestions.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, stage G run 1 (2026-11-30): the windows the server opens (examine, loot), the server's questions, the Spellbook's
 * spell menu and the groundwork they share (PersonalUIServerWindows.h). No client: made-up appraisals, a made-up loot window's source,
 * a binder with no client. Pictures (-RenderOffscreen) against Reference/<step>/<name>.png and serverwindows1_rects.json (the texture
 * README's "Server windows, run 1"), strict at 100%. The picture helpers are copies of the stage F tests' ones, in this file's namespace.
 */
namespace PersonalUIServerWindowsTests
{
	int32 Css(float V, int32 Step)
	{
		return PersonalUISizes::CssPx(V, Step);
	}

	FACEAppraisalInfo ItemInfo()
	{
		// An item with every kind of line the reference shows: value, burden, workmanship, tinkering, defense bonuses, spells.
		FACEAppraisalInfo I;
		I.ObjectGuid = 0x80001234;
		I.Name = TEXT("Item Name");
		I.bSuccess = true;
		I.bHasValue = true;
		I.Value = 20360;
		I.bHasBurden = true;
		I.Burden = 50;
		I.IntProperties.Add(105, 7);
		I.IntProperties.Add(171, 13);
		I.FloatProperties.Add(29, 1.19);
		I.FloatProperties.Add(150, 1.005);
		I.BoolProperties.Add(22, true);
		I.StringProperties.Add(16, TEXT("A long description."));
		return I;
	}

	FACEAppraisalInfo PlayerInfo()
	{
		FACEAppraisalInfo I;
		I.ObjectGuid = 0x50000002;
		I.Name = TEXT("Test Name");
		I.bSuccess = true;
		I.bIsCreature = true;
		I.Level = 251;
		I.Strength = 375; I.Endurance = 447; I.Coordination = 375; I.Quickness = 405; I.Focus = 430; I.Self = 445;
		I.Health = 689; I.MaxHealth = 689; I.Stamina = 843; I.MaxStamina = 843; I.Mana = 776; I.MaxMana = 776;
		I.StringProperties.Add(5, TEXT("Adventurer"));
		I.IntProperties.Add(30, 1);
		I.StringProperties.Add(21, TEXT("Monarch Name"));
		I.StringProperties.Add(35, TEXT("Patron Name"));
		I.IntProperties.Add(281, 4);
		I.IntProperties.Add(289, 1200);
		I.ArmorLevels = {860, 1214, 1092, 1053, 1191, 826, 1153, 1079, 934};
		I.DamageRating = 41; I.CritDamageRating = 20; I.DamageResistRating = 17; I.CritDamageResistRating = 13;
		I.StringProperties.Add(43, TEXT("28 June 2026"));
		I.IntProperties.Add(125, 7976113);
		I.IntProperties.Add(390, 9);
		return I;
	}

	FACEAppraisalInfo CreatureInfo()
	{
		FACEAppraisalInfo I;
		I.ObjectGuid = 0x80002222;
		I.Name = TEXT("Young Mosswart");
		I.bSuccess = true;
		I.bIsCreature = true;
		I.Level = 12;
		I.Strength = 60; I.Endurance = 70; I.Coordination = 55; I.Quickness = 50; I.Focus = 40; I.Self = 40;
		I.Health = 64; I.MaxHealth = 64; I.Stamina = 120; I.MaxStamina = 120; I.Mana = 40; I.MaxMana = 40;
		return I;
	}

	const TCHAR* SpellDetails = TEXT("Life Magic\nDifficulty: 325\nBase mana: 70\nRange: 5.0 m + 0.250 m per skill point\nBase duration: 240 seconds\n\nIncreases damage the target takes from acid by 185%.\n\nIngredients: Platinum Scarab, Prismatic Taper (4)");

	// --- Pictures (copies of the stage F tests' helpers) ------------------------------------------------------------------------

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

	struct FRefPart
	{
		FString Cls;
		FString Text;
		double X = 0, Y = 0, W = 0, H = 0;
	};

	struct FRef
	{
		bool bValid = false;
		double CW = 0, CH = 0;
		double WX = 0, WY = 0, WW = 0, WH = 0;
		TArray<FRefPart> Parts;
		TArray<FRefPart> Find(const FString& Cls) const
		{
			return Parts.FilterByPredicate([&Cls](const FRefPart& P) { return P.Cls == Cls; });
		}
	};

	TSharedPtr<FJsonObject> LoadRects()
	{
		FString Text;
		TSharedPtr<FJsonObject> Rects;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/serverwindows1_rects.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rects))
		{
			return nullptr;
		}
		return Rects;
	}

	FRef LoadRef(const TSharedPtr<FJsonObject>& Rects, int32 Step, const TCHAR* Name)
	{
		FRef Out;
		const TSharedPtr<FJsonObject>* StepObject = nullptr;
		const TSharedPtr<FJsonObject>* Pic = nullptr;
		if (!Rects || !Rects->TryGetObjectField(FString::FromInt(Step), StepObject) || !(*StepObject)->TryGetObjectField(Name, Pic))
		{
			return Out;
		}
		auto Four = [](const TArray<TSharedPtr<FJsonValue>>* A, double& X, double& Y, double& W, double& H)
		{
			if (A && A->Num() == 4)
			{
				X = (*A)[0]->AsNumber(); Y = (*A)[1]->AsNumber(); W = (*A)[2]->AsNumber(); H = (*A)[3]->AsNumber();
			}
		};
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		double CX = 0, CY = 0;
		if ((*Pic)->TryGetArrayField(TEXT("canvas"), A)) Four(A, CX, CY, Out.CW, Out.CH);
		if ((*Pic)->TryGetArrayField(TEXT("window"), A)) Four(A, Out.WX, Out.WY, Out.WW, Out.WH);
		const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
		if ((*Pic)->TryGetArrayField(TEXT("parts"), Parts))
		{
			for (const TSharedPtr<FJsonValue>& V : *Parts)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				FRefPart P;
				O->TryGetStringField(TEXT("cls"), P.Cls);
				O->TryGetStringField(TEXT("text"), P.Text);
				if (O->TryGetArrayField(TEXT("rect"), A))
				{
					Four(A, P.X, P.Y, P.W, P.H);
				}
				else
				{
					// Some rects are written as one string "x y w h".
					FString S;
					if (O->TryGetStringField(TEXT("rect"), S))
					{
						TArray<FString> N;
						S.ParseIntoArrayWS(N);
						if (N.Num() == 4)
						{
							P.X = FCString::Atod(*N[0]); P.Y = FCString::Atod(*N[1]); P.W = FCString::Atod(*N[2]); P.H = FCString::Atod(*N[3]);
						}
					}
				}
				Out.Parts.Add(P);
			}
		}
		Out.bValid = true;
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

	double MeanDifference(const FPicture& A, const FPicture& B)
	{
		double Sum = 0;
		int64 N = 0;
		for (int32 Y = 0; Y < FMath::Min(A.H, B.H); ++Y)
		{
			for (int32 X = 0; X < FMath::Min(A.W, B.W); ++X)
			{
				const FColor P = A.At(X, Y), Q = B.At(X, Y);
				Sum += (FMath::Abs(P.R - Q.R) + FMath::Abs(P.G - Q.G) + FMath::Abs(P.B - Q.B)) / 3.0;
				++N;
			}
		}
		return N ? Sum / N : 0.0;
	}

	/** A test's desk and windows' file of its own, the new interface on; put back at the end. */
	struct FDeskFixture
	{
		explicit FDeskFixture(const TCHAR* Name)
		{
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".windows.json")));
			FPersonalUIStyle::SetDataDirForTests(FString());
			FPersonalNewInterface::SetActive(true);
		}
		~FDeskFixture()
		{
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::SetSavePathForTests(FString());
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
		}
	};
}

// ---------------------------------------------------------------------------------------------------------------------------
// The groundwork

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServerGroundworkTest, "ACE.Personal.UI.Server.Groundwork",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServerGroundworkTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIServerWindows;
	using namespace PersonalUIBackpack;
	// The drop target registry: a window answers for itself; a window with no entry is not asked.
	const int32 Id = RegisterDropTarget(TEXT("TestDropWindow"), [](FVector2D At, FDropTarget& Out)
	{
		if (At.X < 0.0)
		{
			return false;
		}
		Out.Kind = EDropKind::Retail;
		Out.RetailKind = ERetailKind::Container;
		Out.Container = 0x7000;
		Out.bOwnWindow = true;
		return true;
	});
	FDropTarget T;
	TestTrue(TEXT("registry: the window takes drops"), HasDropTarget(TEXT("TestDropWindow")));
	TestTrue(TEXT("registry: its target on it"), DropTargetAt(TEXT("TestDropWindow"), FVector2D(10.0, 10.0), T) && T.Container == 0x7000 && T.bOwnWindow);
	TestFalse(TEXT("registry: off it, not on it"), DropTargetAt(TEXT("TestDropWindow"), FVector2D(-10.0, 10.0), T));
	TestFalse(TEXT("registry: another window has none"), HasDropTarget(TEXT("Other")));
	UnregisterDropTarget(Id);
	TestFalse(TEXT("registry: unregistered"), HasDropTarget(TEXT("TestDropWindow")));

	// One item dropped on a new window in retail's place goes by own steps (a move into the container), never retail's drop.
	FPersonalUIBackpackSnapshot S;
	S.bValid = true;
	S.PlayerGuid = 0x50000001;
	FPersonalUIBackpackPack Main;
	Main.Guid = S.PlayerGuid;
	Main.bMain = true;
	Main.Name = TEXT("Main pack");
	Main.Slots = 102;
	FPersonalUIBackpackItem Gem;
	Gem.Guid = 0x80000010;
	Gem.Count = 1;
	Main.Items.Add(Gem);
	S.Packs.Add(Main);
	FDropTarget Own;
	Own.Kind = EDropKind::Retail;
	Own.RetailKind = ERetailKind::Container;
	Own.Container = 0x7000;
	Own.bOwnWindow = true;
	const FDropPlan One = PlanDrop(S, {Gem.Guid}, Own, FItemFacts());
	TestTrue(TEXT("one item on the new loot window: one move into the container, outside, at its end"), One.Steps.Num() == 1 && One.Steps[0].Kind == EStepKind::Move
		&& One.Steps[0].Target == 0x7000 && One.Steps[0].bOutside && One.Steps[0].Placement == 4096);
	FDropTarget Retail = Own;
	Retail.bOwnWindow = false;
	const FDropPlan OneRetail = PlanDrop(S, {Gem.Guid}, Retail, FItemFacts());
	TestTrue(TEXT("one item on retail's own loot window: retail's drop (as before)"), OneRetail.Steps.Num() == 1 && OneRetail.Steps[0].Kind == EStepKind::Retail);

	// Retail's silent switches: the server told.
	{
		const FSilentCloses A = SilentCloses(0x7000, 0, false, false, true, 0x7000, 0);
		TestEqual(TEXT("silent switches: a vendor opened over loot: NoLongerViewingContents for the container"), A.LootClosed, 0x7000);
		const FSilentCloses B = SilentCloses(0x7000, 0, false, true, false, 0x7000, 0);
		TestEqual(TEXT("silent switches: a trade opened over loot: the container closed"), B.LootClosed, 0x7000);
		const FSilentCloses C = SilentCloses(0x7000, 0, false, false, false, 0, 0);
		TestEqual(TEXT("silent switches: loot closed by its own close (the session told already): nothing more"), C.LootClosed, 0);
		const FSilentCloses D = SilentCloses(0x7000, 0, false, false, true, 0, 0);
		TestEqual(TEXT("silent switches: the session has nothing open any more: nothing"), D.LootClosed, 0);
		const FSilentCloses E = SilentCloses(0, 0x7000, true, false, false, 0x7000, 0x50000002);
		TestTrue(TEXT("silent switches: loot opened over a trade: CloseTradeNegotiations"), E.bTradeClosed);
		const FSilentCloses F = SilentCloses(0, 0, true, false, false, 0, 0x50000002);
		TestFalse(TEXT("silent switches: a trade closed with no loot opening: nothing"), F.bTradeClosed);
	}

	// Mouse look: ended on open; back on close only when it was toggled.
	{
		bool bActive = true, bToggled = true;
		int32 Sets = 0;
		FMouseLookEnv Env;
		Env.Get = [&bActive, &bToggled](bool& OutToggled) { OutToggled = bToggled; return bActive; };
		Env.Set = [&bActive, &bToggled, &Sets](bool bA, bool bT) { bActive = bA; bToggled = bT; ++Sets; };
		SetMouseLookEnvForTests(&Env);
		ON_SCOPE_EXIT { SetMouseLookEnvForTests(nullptr); };
		OnCursorWindowOpened(TEXT("Loot"));
		TestFalse(TEXT("mouse look: ended when the window opened (toggled)"), bActive);
		OnCursorWindowClosed(TEXT("Loot"));
		TestTrue(TEXT("mouse look: back when it closed (it was toggled)"), bActive && bToggled);
		bToggled = false;
		bActive = true;
		OnCursorWindowOpened(TEXT("Loot"));
		TestFalse(TEXT("mouse look: ended when the window opened (held)"), bActive);
		OnCursorWindowClosed(TEXT("Loot"));
		TestFalse(TEXT("mouse look: not back when it closed (it was held)"), bActive);
		bActive = false;
		const int32 Before = Sets;
		OnCursorWindowOpened(TEXT("Loot"));
		OnCursorWindowClosed(TEXT("Loot"));
		TestEqual(TEXT("mouse look: off when the window opened: nothing changed either way"), Sets, Before);
		// Two windows: back only when the last closes.
		bActive = true;
		bToggled = true;
		OnCursorWindowOpened(TEXT("Loot"));
		OnCursorWindowOpened(TEXT("Vendor"));
		OnCursorWindowClosed(TEXT("Loot"));
		TestFalse(TEXT("mouse look: still off while another window needs the cursor"), bActive);
		OnCursorWindowClosed(TEXT("Vendor"));
		TestTrue(TEXT("mouse look: back when the last closed"), bActive);
	}

	// The hiding rules: the examine window is replaced while the new interface is on; the shared window only while loot is open.
	{
		Register();
		ON_SCOPE_EXIT { PersonalUIServerWindows::Unregister(); FPersonalNewInterface::SetActive(false); };
		FPersonalNewInterface::SetActive(true);
		TestTrue(TEXT("hiding: retail's examine window is replaced"), FPersonalNewInterface::IsWindowReplaced(TEXT("RootGameplay_FloatyExamination_Field")));
		TestFalse(TEXT("hiding: the shared window stays while no loot is open (no binder)"), FPersonalNewInterface::IsWindowReplaced(TEXT("RootGameplay_FloatyEnvPanel_Field")));
		FPersonalNewInterface::SetActive(false);
		TestFalse(TEXT("hiding: nothing with the new interface off"), FPersonalNewInterface::IsWindowReplaced(TEXT("RootGameplay_FloatyExamination_Field")));
	}

	// The step queue: a refusal stops a loot series; the Backpack's series skips it and goes on.
	{
		FQueueSink Sink;
		TArray<int32> Sent;
		Sink.Send = [&Sent](const FStep& Step) { Sent.Add(Step.Item); };
		Sink.Poll = [](const FStep& Step) { return Step.Item == 2 ? EStepState::Refused : EStepState::Done; };
		TArray<FStep> Steps;
		for (int32 I = 1; I <= 4; ++I)
		{
			FStep Step;
			Step.Kind = EStepKind::Move;
			Step.Item = I;
			Steps.Add(Step);
		}
		FQueue Q;
		Q.Start(ESeries::Move, Steps, Sink, 0.0, true);
		for (int32 T2 = 1; T2 < 10 && Q.IsRunning(); ++T2) Q.Tick(double(T2));
		TestEqual(TEXT("queue: a refusal stops the loot series (1, 2 sent; 3 and 4 not)"), Sent, TArray<int32>({1, 2}));
		TestTrue(TEXT("queue: stopped by the refusal"), Q.WasStoppedByRefusal());
		Sent.Reset();
		FQueue Q2;
		Q2.Start(ESeries::Move, Steps, Sink, 0.0);
		for (int32 T2 = 1; T2 < 10 && Q2.IsRunning(); ++T2) Q2.Tick(double(T2));
		TestEqual(TEXT("queue: the Backpack's series skips the refusal and goes on"), Sent, TArray<int32>({1, 2, 3, 4}));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Examine: the model

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServerExamineModelTest, "ACE.Personal.UI.Server.ExamineModel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServerExamineModelTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIExamine;
	using namespace PersonalUIServerWindowsTests;
	const FACEAppraisalInfo Item = ItemInfo();
	const FModel M = ItemModel(Item, nullptr, nullptr);
	TestEqual(TEXT("item: the title is the name"), M.Title, FString(TEXT("Item Name")));
	TestTrue(TEXT("item: Value, Burden, Workmanship as rows"), M.TopRows.Num() == 3 && M.TopRows[0].Label == TEXT("Value") && M.TopRows[1].Label == TEXT("Burden") && M.TopRows[2].Label == TEXT("Workmanship"));
	TestEqual(TEXT("item: the value as retail writes it"), M.TopRows.Num() ? M.TopRows[0].Value : FString(), FString(TEXT("20,360")));
	TestEqual(TEXT("item: the burden"), M.TopRows.Num() > 1 ? M.TopRows[1].Value : FString(), FString(TEXT("50")));
	TestEqual(TEXT("item: the workmanship (retail's text after its label)"), M.TopRows.Num() > 2 ? M.TopRows[2].Value : FString(), FString(TEXT("Flawless (7)")));
	// Every line of retail's text is there, in retail's order: the formatter's text without Value and Burden, Workmanship taken out.
	const FString Retail = ACEAppraisalFormatting::ItemExaminationText(Item, nullptr, false, false, nullptr);
	TArray<FString> RetailLines;
	Retail.ParseIntoArray(RetailLines, TEXT("\n"), true);
	RetailLines.RemoveAll([](const FString& L) { return L.StartsWith(TEXT("Workmanship: ")) || L.TrimStartAndEnd().IsEmpty(); });
	TArray<FString> Shown;
	for (const FLine& L : M.Lines)
	{
		if (!L.Text.IsEmpty())
		{
			Shown.Add(L.Text);
		}
	}
	TestEqual(TEXT("item: every line of retail's text, in retail's order"), Shown, RetailLines);
	TestTrue(TEXT("item: the tinkering line"), Shown.Contains(TEXT("This item has been tinkered 13 times.")));
	TestTrue(TEXT("item: the inscription (it can be inscribed)"), M.bInscription && M.Inscription.IsEmpty());
	// The full text with Value and Burden: the window's rows and lines say the same.
	const FString Full = ACEAppraisalFormatting::ItemExaminationText(Item, nullptr, true, true, nullptr);
	TestTrue(TEXT("item: retail's own Value and Burden lines are the rows' text"), Full.StartsWith(TEXT("Value: 20,360\nBurden: 50")));

	// A colored line: retail's green for an enchantment that raises it.
	FACEAppraisalInfo Enchanted = Item;
	Enchanted.WeaponEnchantments = 2 | (2 << 16);
	const FModel E = ItemModel(Enchanted, nullptr, nullptr);
	const FLine* Melee = E.Lines.FindByPredicate([](const FLine& L) { return L.Text.StartsWith(TEXT("Bonus to Melee Defense:")); });
	TestTrue(TEXT("item: an enchanted line in retail's green"), Melee && Melee->Color.Equals(FLinearColor::Green));

	// The waiting state and a failed appraisal use retail's texts.
	const FModel W = WaitingModel(0x80001000, TEXT("Sword"));
	TestTrue(TEXT("waiting: retail's texts"), W.bWaiting && W.TopRows.Num() == 2 && W.TopRows[0].Value == TEXT("???") && W.TopRows[1].Value == TEXT("Unknown")
		&& W.Lines.Num() == 1 && W.Lines[0].Text == TEXT("Waiting for the server's appraisal..."));
	FACEAppraisalInfo Failed;
	Failed.ObjectGuid = 0x80001001;
	Failed.Name = TEXT("Thing");
	const FModel F = ItemModel(Failed, nullptr, nullptr);
	TestTrue(TEXT("failed: Value ???, Burden Unknown, You fail to appraise the item."), F.TopRows.Num() == 2 && F.TopRows[0].Value == TEXT("???")
		&& F.Lines.ContainsByPredicate([](const FLine& L) { return L.Text == TEXT("You fail to appraise the item."); }));

	// A player: the stats, the drawing's groups, Enlightenment from the server's value, the legend; Health without retail's space.
	const FModel P = CharacterModel(PlayerInfo(), {TEXT("Male Umbraen"), TEXT("Adventurer"), TEXT("Non-Player Killer")}, TEXT("Allegiance Name"), true);
	TestEqual(TEXT("player: the character layout"), int32(P.Kind), int32(EKind::Player));
	TestEqual(TEXT("player: the level"), P.Level, FString(TEXT("251")));
	TestEqual(TEXT("player: nine stat rows"), P.Stats.Num(), 9);
	TestEqual(TEXT("player: Health reads 689/689 (100%)"), P.Stats.Num() == 9 ? P.Stats[6].Value : FString(), FString(TEXT("689/689 (100%)")));
	TArray<FString> Extras;
	for (const FRow& R : P.Extras)
	{
		Extras.Add(R.bHeading ? (R.Label.IsEmpty() ? FString(TEXT("|")) : TEXT("# ") + R.Label) : R.Label + TEXT("=") + R.Value);
	}
	const TArray<FString> Wanted = {TEXT("# Allegiance Name"), TEXT("Society=Radiant Blood, Master"), TEXT("Monarch=Monarch Name"), TEXT("Patron=Patron Name"),
		TEXT("# Armor Level"), TEXT("Head/Chest/Groin=AL: 860/1214/1092"), TEXT("Bicep/Wrist/Hand=AL: 1053/1191/826"), TEXT("Thigh/Shin/Foot=AL: 1153/1079/934"),
		TEXT("# Ratings"), TEXT("Dmg/CritDmg=%Rating: 41/20"), TEXT("Dmg/CritDmg=%Resist: 17/13"),
		TEXT("|"), TEXT("Arrived in Dereth=28 June 2026"), TEXT("Time in Dereth=3mo 2d 7h 35m 13s"), TEXT("Enlightenment=9")};
	TestEqual(TEXT("player: the rows after the stats, in the drawing's groups and order"), Extras, Wanted);
	TestEqual(TEXT("player: the legend"), P.Legend, FString(TEXT("* = Unenchantable")));
	// A creature: its kind, the level, the stats; no Enlightenment.
	const FModel C = CharacterModel(CreatureInfo(), {TEXT("Mosswart")}, FString(), false);
	TestEqual(TEXT("creature: the creature layout"), int32(C.Kind), int32(EKind::Creature));
	TestTrue(TEXT("creature: no extra rows"), C.Extras.Num() == 0);
	TestEqual(TEXT("creature: 64/64 (100%)"), C.Stats.Num() == 9 ? C.Stats[6].Value : FString(), FString(TEXT("64/64 (100%)")));
	// A spell: the school, the rows with the drawing's labels, the description, the ingredients.
	const FModel Sp = SpellModel(5345, TEXT("Olthoi's Gift"), 0x06003000, SpellDetails);
	TestEqual(TEXT("spell: the school"), Sp.School, FString(TEXT("Life Magic")));
	TArray<FString> Rows;
	for (const FRow& R : Sp.SpellRows)
	{
		Rows.Add(R.Label + TEXT("=") + R.Value);
	}
	TestEqual(TEXT("spell: the rows"), Rows, TArray<FString>({TEXT("Difficulty=325"), TEXT("Base Mana=70"), TEXT("Range=5.0 m + 0.250 m per skill point"), TEXT("Base Duration=240 seconds")}));
	TestEqual(TEXT("spell: the description"), Sp.Description, FString(TEXT("Increases damage the target takes from acid by 185%.")));
	TestEqual(TEXT("spell: the ingredients"), Sp.Ingredients, FString(TEXT("Ingredients: Platinum Scarab, Prismatic Taper (4)")));
	// The window's sizes: the references' widths; 2026-11-30 (gvbz, audit): one height for all kinds.
	TestTrue(TEXT("sizes: item 360 wide, the one height"), InsideCss(M).Equals(FVector2D(360.0, double(DefaultHeightCss))));
	TestTrue(TEXT("sizes: spell 360 wide, the one height"), InsideCss(Sp).Equals(FVector2D(360.0, double(DefaultHeightCss))));
	TestTrue(TEXT("sizes: creature 360 wide, the one height"), InsideCss(C).Equals(FVector2D(360.0, double(DefaultHeightCss))));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Examine: opening, following, toggling, closing, the inscription, the switch, Escape

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServerExamineWindowTest, "ACE.Personal.UI.Server.ExamineWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServerExamineWindowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIExamine;
	using namespace PersonalUIServerWindowsTests;
	FDeskFixture Desk(TEXT("ServerExamine"));
	uint64 Serial = 0;
	int32 RequestedGuid = 0, Selected = 0;
	TArray<int32> Identified;
	TArray<FString> Inscribed;
	FTestEnv Env;
	Env.Identify = [&](int32 Guid) { Identified.Add(Guid); ++Serial; RequestedGuid = Guid; };
	Env.SetInscription = [&](int32 Guid, const FString& Text) { Inscribed.Add(FString::Printf(TEXT("%08X %s"), uint32(Guid), *Text)); };
	Env.SelectedObject = [&] { return Selected; };
	Env.PlayerName = [] { return FString(TEXT("+Gvbz")); };
	Env.AccountName = [] { return FString(TEXT("acct")); };
	Env.IsMine = [](int32) { return true; };
	Env.RequestSerial = [&] { return Serial; };
	Env.RequestGuid = [&] { return RequestedGuid; };
	SetEnvForTests(&Env);
	ON_SCOPE_EXIT { SetEnvForTests(nullptr); };
	FACEAppraisalInfo Info = ItemInfo();
	Info.ObjectDescriptionFlags = 2;

	// An appraisal the player asked for opens the window.
	Selected = Info.ObjectGuid;
	++Serial;
	RequestedGuid = Info.ObjectGuid;
	HandleAppraisal(Info);
	TestTrue(TEXT("open: an appraisal opens the window"), IsOpen() && PersonalUIWindows::IsOpen(WindowId));
	TestEqual(TEXT("open: the item"), Shown().Guid, Info.ObjectGuid);
	TestTrue(TEXT("open: it shows the selection"), IsShowingSelection());
	// The Examine key or the glass on the object shown: it closes (retail's own request is not shown).
	++Serial;
	OnExamineCommand(true, TEXT("test"));
	TestFalse(TEXT("toggle: closed"), IsOpen() || PersonalUIWindows::IsOpen(WindowId));
	HandleAppraisal(Info);
	TestFalse(TEXT("toggle: the reply to retail's request is not shown"), IsOpen());
	// A new request: shown again.
	++Serial;
	HandleAppraisal(Info);
	TestTrue(TEXT("again: a new request shows it"), IsOpen());
	// A reply for another object than the one asked for: not shown.
	FACEAppraisalInfo Other = ItemInfo();
	Other.ObjectGuid = 0x80009999;
	HandleAppraisal(Other);
	TestEqual(TEXT("filter: a reply for another object is not shown"), Shown().Guid, Info.ObjectGuid);
	// It follows the selection: the waiting state and a request for the new object.
	Selected = 0x80005555;
	HandleSelection(0x80005555, TEXT("Shield"), true);
	TestTrue(TEXT("follow: the waiting state for the new selection"), Shown().bWaiting && Shown().Guid == 0x80005555 && Shown().Title == TEXT("Shield"));
	TestTrue(TEXT("follow: a request for it"), Identified.Num() && Identified.Last() == 0x80005555);
	// The same object again: nothing more.
	const int32 Requests = Identified.Num();
	HandleSelection(0x80005555, TEXT("Shield"), true);
	TestEqual(TEXT("follow: the same object again: no request"), Identified.Num(), Requests);
	// The selection cleared (a click elsewhere in the world): it stays open (2026-11-30, gvbz's audit; before: it closed, as retail's).
	HandleSelection(0, FString(), false);
	TestTrue(TEXT("cleared: it stays open, showing what it showed"), IsOpen() && Shown().Guid == 0x80005555);
	// A spell stays when the selection is cleared.
	Show(SpellModel(5345, TEXT("Olthoi's Gift"), 0, SpellDetails), TEXT("test"));
	HandleSelection(0, FString(), false);
	TestTrue(TEXT("spell: the selection cleared, it stays"), IsOpen() && Shown().Kind == EKind::Spell);
	Close(TEXT("test"));

	// The inscription: retail's commit (changed: SetInscription and a read back), Escape leaves it unchanged.
	++Serial;
	RequestedGuid = Info.ObjectGuid;
	HandleAppraisal(Info);
	TestTrue(TEXT("inscription: it can be written (the player's, inscribable)"), Shown().bCanEdit && Shown().bInscription);
	TestTrue(TEXT("inscription: the edit begins"), BeginInscriptionEdit());
	Identified.Reset();
	CommitInscription(TEXT("Mine"), TEXT("test"));
	TestEqual(TEXT("inscription: SetInscription sent"), Inscribed, TArray<FString>({FString::Printf(TEXT("%08X Mine"), uint32(Info.ObjectGuid))}));
	TestTrue(TEXT("inscription: the item read back"), Identified.Num() == 1 && Identified[0] == Info.ObjectGuid);
	TestTrue(TEXT("inscription: shown at once, signed"), Shown().Inscription == TEXT("Mine") && Shown().Scribe == TEXT("+Gvbz"));
	BeginInscriptionEdit();
	CancelInscription();
	TestEqual(TEXT("inscription: Escape sends nothing"), Inscribed.Num(), 1);
	BeginInscriptionEdit();
	CommitInscription(TEXT("Mine"), TEXT("test"));
	TestEqual(TEXT("inscription: unchanged sends nothing"), Inscribed.Num(), 1);
	// Someone else's inscription cannot be written.
	FACEAppraisalInfo Theirs = Info;
	Theirs.StringProperties.Add(8, TEXT("Somebody"));
	Theirs.Inscription = TEXT("Theirs");
	++Serial;
	HandleAppraisal(Theirs);
	TestFalse(TEXT("inscription: another's cannot be written"), Shown().bCanEdit || BeginInscriptionEdit());

	// Escape closes it (the windows' Escape order).
	TestTrue(TEXT("Escape: open before"), IsOpen());
	FPersonalNewInterface::HandleEscape(false);
	TestFalse(TEXT("Escape: it closes"), PersonalUIWindows::IsOpen(WindowId));
	Tick(0.f);

	// The interface switch closes it.
	++Serial;
	HandleAppraisal(Info);
	TestTrue(TEXT("switch: open before"), IsOpen());
	PersonalUIServerWindows::OnInterfaceSwitched(false);
	TestFalse(TEXT("switch: closed at the switch"), IsOpen() || PersonalUIWindows::IsOpen(WindowId));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The Spellbook's spell menu and double click

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServerSpellMenuTest, "ACE.Personal.UI.Server.SpellMenu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServerSpellMenuTest::RunTest(const FString& Parameters)
{
	// Automation build 3 second changes (gvbz, 2026-12-05): Examine is the spell menu's first row.
	TestEqual(TEXT("menu rows: Examine, Add to Shortcut Menu, Remove from Spellbook"), PersonalUISpells::MenuRowTexts(),
		TArray<FString>({TEXT("Examine"), TEXT("Add to Shortcut Menu"), TEXT("Remove from Spellbook")}));
	TArray<int32> Examined, Bound;
	TArray<FString> Notices, Chat;
	TSet<int32> Filled;
	PersonalUISpells::FEnv Env;
	Env.DeckOn = [] { return true; };
	Env.DeckFourthRow = [] { return false; };
	Env.DeckSlotEmpty = [&Filled](int32 Index) { return !Filled.Contains(Index); };
	Env.DeckBind = [&Bound, &Filled](int32 Index, int32 Spell) { Bound.Add(Index); Filled.Add(Index); return true; };
	Env.Notice = [&Notices](const FString& Text) { Notices.Add(Text); };
	Env.Chat = [&Chat](const FString& Text) { Chat.Add(Text); };
	TArray<FString> Sources;
	Env.Examine = [&Examined, &Sources](int32 Spell) { Examined.Add(Spell); Sources.Add(PersonalUISpells::ExamineSource()); return true; };
	PersonalUISpells::SetEnvForTests(&Env);
	ON_SCOPE_EXIT { PersonalUISpells::SetEnvForTests(nullptr); };
	TestTrue(TEXT("Examine: the examine window for the spell"), PersonalUISpells::ExamineSpell(5345, TEXT("test")) && Examined == TArray<int32>({5345}));
	// Automation build B: the examine window is told the real source (the effects window's menu, not the Spellbook's).
	PersonalUISpells::ExamineSpell(5345, TEXT("the effects window's menu"));
	TestEqual(TEXT("the examine window's source: the effects window's menu"), Sources, TArray<FString>({TEXT("test"), TEXT("the effects window's menu")}));
	TestEqual(TEXT("outside an Examine: the Spellbook's menu"), FString(PersonalUISpells::ExamineSource()), FString(TEXT("the Spellbook's menu")));
	// Add to Shortcut Menu and the double click: the first empty slot of the page shown.
	const int32 First = PersonalUISpells::AddToDeck(5345, TEXT("menu"));
	TestTrue(TEXT("Add to Shortcut Menu: a slot of the page shown"), First != INDEX_NONE && Bound.Num() == 1);
	const int32 Second = PersonalUISpells::AddToDeck(5346, TEXT("double click"));
	TestTrue(TEXT("double click: the next empty slot"), Second != INDEX_NONE && Second != First);
	// A full page: the notice, nothing bound, no chat line.
	for (int32 I = 0; I < 48; ++I)
	{
		Filled.Add(I);
	}
	const int32 Bound0 = Bound.Num();
	TestEqual(TEXT("full page: nothing"), PersonalUISpells::AddToDeck(5347, TEXT("menu")), INDEX_NONE);
	TestEqual(TEXT("full page: nothing bound"), Bound.Num(), Bound0);
	TestEqual(TEXT("full page: the notice"), Notices, TArray<FString>({FString(PersonalUISpells::PageFullNotice)}));
	TestEqual(TEXT("full page: no chat line"), Chat.Num(), 0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Loot

namespace PersonalUIServerWindowsTests
{
	/** A made-up chest: a container with two side packs and five items; the character with a main pack and two side packs. */
	struct FLootWorld
	{
		int32 Container = 0x7A000001;
		int32 Shown = 0x7A000001;
		TArray<int32> Packs = {0x7A000101, 0x7A000102};
		TMap<int32, TArray<int32>> Items;
		TMap<int32, FACEWorldObject> Objects;
		int32 Closed = 0;
		TArray<int32> Examined;
		TArray<int32> Selected;
		FPersonalUIBackpackSnapshot Snapshot;

		FLootWorld()
		{
			Items.Add(Container, {0x7B000001, 0x7B000002, 0x7B000003, 0x7B000004, 0x7B000005});
			Items.Add(0x7A000101, {0x7B000011});
			Items.Add(0x7A000102, {});
			auto Add = [this](int32 Guid, const TCHAR* Name, int32 Stack, int32 Items2, int32 Packs2)
			{
				FACEWorldObject O;
				O.Guid = Guid;
				O.Name = Name;
				O.StackSize = Stack;
				O.ItemsCapacity = Items2;
				O.ContainersCapacity = Packs2;
				Objects.Add(Guid, O);
			};
			Add(Container, TEXT("Chest"), 1, 60, 10);
			Add(0x7A000101, TEXT("Sack"), 1, 24, 0);
			Add(0x7A000102, TEXT("Pouch"), 1, 24, 0);
			Add(0x7B000001, TEXT("Wand"), 1, 0, 0);
			Add(0x7B000002, TEXT("Armor"), 2, 0, 0);
			Add(0x7B000003, TEXT("Armor"), 4, 0, 0);
			Add(0x7B000004, TEXT("Wand"), 1, 0, 0);
			Add(0x7B000005, TEXT("Armor"), 1, 0, 0);
			Add(0x7B000011, TEXT("Gem"), 1, 0, 0);
			Snapshot.bValid = true;
			Snapshot.PlayerGuid = 0x50000001;
			FPersonalUIBackpackPack Main;
			Main.Guid = 0x50000001;
			Main.bMain = true;
			Main.Name = TEXT("Main pack");
			Main.Slots = 102;
			for (int32 I = 0; I < 3; ++I)
			{
				FPersonalUIBackpackItem It;
				It.Guid = 0x80000100 + I;
				Main.Items.Add(It);
			}
			FPersonalUIBackpackPack Salvage;
			Salvage.Guid = 0x80000200;
			Salvage.Name = TEXT("Salvage");
			Salvage.Slots = 24;
			FPersonalUIBackpackPack Junk;
			Junk.Guid = 0x80000300;
			Junk.Name = TEXT("Junk");
			Junk.Slots = 24;
			FPersonalUIBackpackPack Components;
			Components.Guid = 0x80000400;
			Components.Name = TEXT("Components");
			Components.Slots = 24;
			Snapshot.Packs = {Main, Salvage, Junk, Components};
			Snapshot.PackPlaces = 7;
		}

		PersonalUILoot::FSource Source()
		{
			PersonalUILoot::FSource S;
			S.Container = [this] { return Container; };
			S.Shown = [this] { return Container ? Shown : 0; };
			S.ShowPack = [this](int32 Pack) { Shown = Pack; };
			S.CloseRetail = [this] { Closed = Container; Container = 0; };
			S.Object = [this](int32 Guid, FACEWorldObject& Out) { const FACEWorldObject* O = Objects.Find(Guid); if (O) Out = *O; return O != nullptr; };
			S.Packs = [this](int32 C) { return C == Container ? Packs : TArray<int32>(); };
			S.Items = [this](int32 P) { const TArray<int32>* I = Items.Find(P); return I ? *I : TArray<int32>(); };
			// Retail's rule made up: the Armor joins a stack in the main pack (0x80000101); the rest go to the main pack.
			S.Pickup = [this](int32 Item, int32& Into, int32& Merge)
			{
				const FACEWorldObject* O = Objects.Find(Item);
				Into = 0x50000001;
				Merge = O && O->Name == TEXT("Armor") && O->StackSize > 1 ? 0x80000101 : 0;
			};
			S.Select = [this](int32 Guid) { Selected.Add(Guid); };
			S.Examine = [this](int32 Guid) { Examined.Add(Guid); };
			return S;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServerLootTest, "ACE.Personal.UI.Server.Loot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServerLootTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIServerWindowsTests;
	using namespace PersonalUILoot;
	using namespace PersonalUIBackpack;
	FDeskFixture Desk(TEXT("ServerLoot"));
	FLootWorld W;
	const FSource Src = W.Source();
	SetSourceForTests(&Src);
	PersonalUIBackpack::SetSnapshotForTests(&W.Snapshot);
	ON_SCOPE_EXIT { SetSourceForTests(nullptr); PersonalUIBackpack::SetSnapshotForTests(nullptr); PersonalUILoot::Reset(); };
	// It opens with retail's container, and closes by retail's own close (the server told).
	PersonalUILoot::Tick(0.f);
	TestTrue(TEXT("open: the window shows retail's open container"), IsOpen() && PersonalUIWindows::IsOpen(WindowId));
	TestEqual(TEXT("open: the row's items"), RowItems().Num(), 5);
	// Selection: the Backpack's rules.
	PersonalUILoot::ItemPressed(0x7B000001, false, false);
	PersonalUILoot::ItemClicked(0x7B000001, false, false);
	PersonalUILoot::ItemClicked(0x7B000003, true, false);
	PersonalUILoot::ItemClicked(0x7B000004, true, false);
	TestEqual(TEXT("selection: a click and two Ctrl clicks"), PersonalUILoot::Selection().Get(), TArray<int32>({0x7B000001, 0x7B000003, 0x7B000004}));
	PersonalUILoot::ItemClicked(0x7B000002, false, false);
	PersonalUILoot::ItemClicked(0x7B000004, false, true);
	TestEqual(TEXT("selection: a click then Shift: the range in the row's order"), PersonalUILoot::Selection().Num(), 3);
	// The menu, in the decided order.
	TArray<FPersonalUIMenuItem> Menu = MenuFor(0x7B000003);
	TArray<FString> Rows;
	for (const FPersonalUIMenuItem& I : Menu)
	{
		Rows.Add(I.Text);
	}
	TestEqual(TEXT("menu: Examine, Loot Selected, Loot All, Move to Pack"), Rows, TArray<FString>({TEXT("Examine"), TEXT("Loot Selected"), TEXT("Loot All"), TEXT("Move to Pack")}));
	TArray<FString> Packs;
	if (Menu.Num() == 4)
	{
		for (const FPersonalUIMenuItem& I : Menu[3].Sub)
		{
			Packs.Add(I.Text);
		}
	}
	TestEqual(TEXT("menu: Move to Pack's packs: Main pack first, then the side packs by name"), Packs, TArray<FString>({TEXT("Main pack"), TEXT("Salvage"), TEXT("Junk"), TEXT("Components")}));
	TestTrue(TEXT("menu: the item right-clicked was selected, the selection kept"), PersonalUILoot::Selection().IsSelected(0x7B000003) && PersonalUILoot::Selection().Num() == 3);
	// Examine: the request for the item right-clicked.
	PickRow(ERow::Examine, 0, 0x7B000003);
	TestEqual(TEXT("Examine: the request"), W.Examined, TArray<int32>({0x7B000003}));
	// Loot Selected, Loot All, Move to Pack: the steps.
	const FDropPlan Sel = PlanLoot({0x7B000002, 0x7B000003, 0x7B000004});
	TestTrue(TEXT("Loot Selected: the stacks join (retail's rule), the wand goes to the main pack's end"), Sel.Steps.Num() == 3
		&& Sel.Steps[0].Kind == EStepKind::Merge && Sel.Steps[0].Target == 0x80000101
		&& Sel.Steps[1].Kind == EStepKind::Merge
		&& Sel.Steps[2].Kind == EStepKind::Move && Sel.Steps[2].Target == 0x50000001 && Sel.Steps[2].Placement == 3);
	const FDropPlan All = PlanLoot(RowItems());
	TestEqual(TEXT("Loot All: every item of the pack shown"), All.Steps.Num(), 5);
	int32 Moves = 0;
	int32 LastPlace = -1;
	bool bOrdered = true;
	for (const FStep& S2 : All.Steps)
	{
		if (S2.Kind == EStepKind::Move)
		{
			bOrdered &= S2.Placement > LastPlace;
			LastPlace = S2.Placement;
			++Moves;
		}
	}
	TestTrue(TEXT("Loot All: the moves one after another at the pack's end"), Moves == 3 && bOrdered);
	const FDropPlan ToJunk = PersonalUILoot::PlanMoveToPack({0x7B000002, 0x7B000003}, 0x80000300);
	TestTrue(TEXT("Move to Pack: each to the pack's end, never joining a stack"), ToJunk.Steps.Num() == 2 && ToJunk.Steps[0].Kind == EStepKind::Move
		&& ToJunk.Steps[0].Target == 0x80000300 && ToJunk.Steps[0].Placement == 0 && ToJunk.Steps[1].Placement == 1);
	// A side pack shown as retail shows it (its slot clicked).
	PackClicked(0x7A000101);
	TestEqual(TEXT("pack: its items"), RowItems(), TArray<int32>({0x7B000011}));
	PackClicked(W.Container);
	// Drags out (foreign drags): onto a pack slot, a pack.
	FDropTarget Slot;
	Slot.Kind = EDropKind::PackSlot;
	Slot.Pack = 0x80000200;
	Slot.Slot = 0;
	const FDropPlan Out = PlanForeignDrop({0x7B000001, 0x7B000004}, Slot);
	TestTrue(TEXT("drag out: onto a pack slot, one move each from that slot on"), Out.Steps.Num() == 2 && Out.Steps[0].Kind == EStepKind::Move
		&& Out.Steps[0].Target == 0x80000200 && Out.Steps[0].Placement == 0 && Out.Steps[1].Placement == 1);
	FDropTarget PackT;
	PackT.Kind = EDropKind::Pack;
	PackT.Pack = 0x50000001;
	PackT.Slot = 0;
	const FDropPlan OutPack = PlanForeignDrop({0x7B000001}, PackT);
	TestTrue(TEXT("drag out: onto a pack: at its end"), OutPack.Steps.Num() == 1 && OutPack.Steps[0].Target == 0x50000001 && OutPack.Steps[0].Placement == 3);
	FDropTarget Back;
	Back.Kind = EDropKind::Retail;
	Back.RetailKind = ERetailKind::Container;
	Back.Container = W.Container;
	Back.bOwnWindow = true;
	TestEqual(TEXT("drag out: back onto the loot window: nothing"), PlanForeignDrop({0x7B000001}, Back).Steps.Num(), 0);
	// Drags in: one item, several, a pack (own steps into the container).
	const FDropPlan In1 = PlanDrop(W.Snapshot, {int32(0x80000100)}, Back, FItemFacts());
	TestTrue(TEXT("drag in: one item: a move into the container"), In1.Steps.Num() == 1 && In1.Steps[0].Kind == EStepKind::Move && In1.Steps[0].Target == W.Container);
	const FDropPlan In2 = PlanDrop(W.Snapshot, {int32(0x80000100), int32(0x80000101)}, Back, FItemFacts());
	TestTrue(TEXT("drag in: several: a move each"), In2.Steps.Num() == 2);
	FPersonalUIBackpackSnapshot WithPackItems = W.Snapshot;
	FPersonalUIBackpackItem InJunk;
	InJunk.Guid = 0x80000301;
	WithPackItems.Packs[2].Items.Add(InJunk);
	const FPackDropPlan InPack = PlanPackDrop(WithPackItems, FOpenPacks(), 0x80000300, Back, FItemFacts());
	TestTrue(TEXT("drag in: a pack: its contents into the container"), InPack.Kind == EPackDrop::Contents && InPack.Plan.Steps.Num() == 1 && InPack.Plan.Steps[0].Target == W.Container);
	// The close: retail's own (the server told), the window gone.
	CloseByPlayer(TEXT("test"));
	TestEqual(TEXT("close: retail's close for the container"), W.Closed, 0x7A000001);
	TestFalse(TEXT("close: the window gone"), IsOpen() || PersonalUIWindows::IsOpen(WindowId));
	// Retail closed it (the server, walking away): the window follows.
	W.Container = 0x7A000001;
	PersonalUILoot::Tick(0.f);
	TestTrue(TEXT("again: open"), IsOpen());
	W.Container = 0;
	PersonalUILoot::Tick(0.f);
	TestFalse(TEXT("retail's close: the window follows"), IsOpen() || PersonalUIWindows::IsOpen(WindowId));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The server's questions

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServerQuestionsTest, "ACE.Personal.UI.Server.Questions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServerQuestionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIServerQuestions;
	// The forms: the accepting button at the left, the cancelling one at the right; Escape and Close answer No (or OK).
	const FPersonalUIConfirmForm C = ConfirmationForm(TEXT("Swear?"));
	TestEqual(TEXT("confirmation: Yes left, No right"), C.ShownButtons(), TArray<FString>({TEXT("Yes"), TEXT("No")}));
	TestEqual(TEXT("confirmation: Escape answers No"), C.Cancel, FString(TEXT("No")));
	TestTrue(TEXT("confirmation: no title (the server's question)"), C.Title.IsEmpty());
	const FPersonalUIConfirmForm M = ManaStoneForm(TEXT("Sword"));
	TestEqual(TEXT("mana stone: retail's text"), M.Text, FString(TEXT("Are you sure you want to attempt to destroy your Sword and drain its mana into this stone?")));
	TestEqual(TEXT("mana stone: Yes left, No right"), M.ShownButtons(), TArray<FString>({TEXT("Yes"), TEXT("No")}));
	const FPersonalUIConfirmForm P = PopupForm(TEXT("The server is going down."));
	TestEqual(TEXT("popup: OK"), P.ShownButtons(), TArray<FString>({TEXT("OK")}));

	// The flow, through retail's own state (a binder with no client: nothing goes out; the answers' effects on retail's state are seen).
	const TSharedRef<FACESession> Session = MakeShared<FACESession>();
	FPersonalNewInterface::SetInWorldForTests(*Session, 0x50000001);
	FPersonalNewInterface::SetServerSessionForTests(Session);
	UACEUIGameplayBinder* Binder = NewObject<UACEUIGameplayBinder>();
	TArray<FString> Asked;
	TFunction<void(const FString&)> Pending;
	SetAskForTests([&Asked, &Pending](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
	{
		Asked.Add(Form.Name + TEXT(": ") + Form.Text);
		Pending = MoveTemp(OnAnswer);
		return true;
	});
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { SetAskForTests(nullptr); FPersonalNewInterface::SetServerSessionForTests(nullptr); FPersonalNewInterface::SetActive(bWasActive); Reset(); };
	// A confirmation in retail's box (retail's own: resigning a chess game): the new window asks it; No: retail's answer (the question gone).
	FPersonalNewInterface::SetChessResignQuestionForTests(Binder, true);
	TestTrue(TEXT("confirmation: the takeover takes retail's refresh"), FPersonalNewInterface::TakeServerConfirmation(Binder));
	TestEqual(TEXT("confirmation: asked in the new window"), Asked, TArray<FString>({TEXT("ServerConfirmation: Are you sure you want to resign this game?")}));
	TestEqual(TEXT("confirmation: shown"), int32(Shown()), int32(EKind::Confirmation));
	FPersonalNewInterface::TakeServerConfirmation(Binder);
	TestEqual(TEXT("confirmation: asked once"), Asked.Num(), 1);
	if (Pending) { const auto Answer = Pending; Pending = nullptr; Answer(TEXT("No")); }
	TestFalse(TEXT("confirmation No: retail's answer (its question gone)"), FPersonalNewInterface::IsChessResignQuestionForTests(Binder));
	FPersonalNewInterface::SetChessResignQuestionForTests(Binder, true);
	FPersonalNewInterface::TakeServerConfirmation(Binder);
	if (Pending) { const auto Answer = Pending; Pending = nullptr; Answer(TEXT("Yes")); }
	TestFalse(TEXT("confirmation Yes: retail's answer"), FPersonalNewInterface::IsChessResignQuestionForTests(Binder));
	// The server's own confirmation (0x0274) is asked with its text.
	Asked.Reset();
	FPersonalNewInterface::AddConfirmationForTests(*Session, 7, 0x1234, TEXT("Do you wish to join the fellowship?"));
	FPersonalNewInterface::TakeServerConfirmation(Binder);
	TestEqual(TEXT("server confirmation: asked with its text"), Asked, TArray<FString>({TEXT("ServerConfirmation: Do you wish to join the fellowship?")}));
	// A popup waits while a confirmation is open.
	FPersonalNewInterface::AddServerPopupForTests(*Session, TEXT("Welcome."));
	FPersonalNewInterface::TakeServerPopup(Binder);
	TestEqual(TEXT("popup: waits for the confirmation"), Asked.Num(), 1);
	Reset();
	Pending = nullptr;
	// The mana stone question: asked; No and Yes through retail's answer (its state cleared).
	Asked.Reset();
	FACEWorldObject Target;
	Target.Guid = 0x80004444;
	Target.Name = TEXT("Sword");
	FPersonalNewInterface::TakeManaStoneConfirmation(Binder, 0x80003333, Target);
	TestEqual(TEXT("mana stone: asked"), Asked, TArray<FString>({TEXT("ManaStoneConfirmation: Are you sure you want to attempt to destroy your Sword and drain its mana into this stone?")}));
	int32 Src = 0, Tgt = 0;
	FPersonalNewInterface::ManaStoneQuestion(Binder, Src, Tgt);
	TestTrue(TEXT("mana stone: retail's state set as its own question sets it"), Src == 0x80003333 && Tgt == 0x80004444);
	if (Pending) { const auto Answer = Pending; Pending = nullptr; Answer(TEXT("No")); }
	FPersonalNewInterface::ManaStoneQuestion(Binder, Src, Tgt);
	TestTrue(TEXT("mana stone No: retail's answer (its state cleared)"), Src == 0 && Tgt == 0);
	FPersonalNewInterface::TakeManaStoneConfirmation(Binder, 0x80003333, Target);
	if (Pending) { const auto Answer = Pending; Pending = nullptr; Answer(TEXT("Yes")); }
	FPersonalNewInterface::ManaStoneQuestion(Binder, Src, Tgt);
	TestTrue(TEXT("mana stone Yes: retail's answer (its state cleared)"), Src == 0 && Tgt == 0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pictures

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServerPicturesTest, "ACE.Personal.UI.Server.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServerPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIServerWindowsTests;
	using namespace PersonalUIExamine;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FDeskFixture Fixture(TEXT("ServerPictures"));
	const TSharedPtr<FJsonObject> Rects = LoadRects();
	if (!Rects)
	{
		AddInfo(TEXT("The references (-PersonalUITheme=, Reference/serverwindows1_rects.json) are not on this computer: pictures only."));
	}
	const FString Out = PictureDir() / TEXT("ServerWindows1");
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	TArray<FString> Summary;

	// The models as the references draw them.
	FModel Item;
	Item.Kind = EKind::Item;
	Item.Title = TEXT("Item Name");
	Item.TopRows = {{TEXT("Value"), TEXT("20,360"), FLinearColor::White}, {TEXT("Burden"), TEXT("50"), FLinearColor::White}, {TEXT("Workmanship"), TEXT("Flawless (7)"), FLinearColor::White}};
	for (FRow& R : Item.TopRows) R.Color = FLinearColor::FromSRGBColor(FColor(0x79, 0xD2, 0x79));
	Item.Lines = {{TEXT("This item has been tinkered 13 times."), PersonalUIText::Ink()}, {FString(), FLinearColor::White},
		{TEXT("Bonus to Melee Defense: +19.0%."), PersonalUIText::Ink()}, {TEXT("Bonus to Magic Defense: +0.5%."), PersonalUIText::Ink()}, {FString(), FLinearColor::White},
		{TEXT("Spells: Nether Bolt VII, Aura of Incantation of Defender Self"), PersonalUIText::Ink()}, {FString(), FLinearColor::White},
		{TEXT("A long description that runs past the box so it scrolls, as the reference's bar shows: the rest of the item's text follows under it."), PersonalUIText::Ink()}};
	Item.bInscription = true;
	Item.bCanEdit = true;
	const FModel Spell = SpellModel(5345, TEXT("Olthoi's Gift"), 0, SpellDetails);
	FModel Player = CharacterModel(PlayerInfo(), {TEXT("Male Umbraen"), TEXT("Adventurer"), TEXT("Non-Player Killer")}, TEXT("Allegiance Name"), true);
	FModel Creature = CharacterModel(CreatureInfo(), {TEXT("Mosswart")}, FString(), false);
	for (FModel* M : {&Player, &Creature})
	{
		for (FRow& R : M->Stats) R.Color = FLinearColor::FromSRGBColor(FColor(0x79, 0xD2, 0x79));
	}
	struct FShot
	{
		const TCHAR* Name;
		const FModel* Model;
		/** 2026-11-30: the reference's inside height (css px). The window has one height for all kinds now; each picture is taken with the
		 * window sized to its reference's height, so the pair compares the same window size. */
		float HeightCss;
	};
	const FShot Shots[] = {{TEXT("Examine_Item"), &Item, 383.f}, {TEXT("Examine_Spell"), &Spell, 332.f}, {TEXT("Examine_Player"), &Player, 841.f},
		{TEXT("Examine_Creature"), &Creature, 412.f}};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1300.f, Step), Css(1100.f, Step));
		const int32 M = Css(48.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		for (const FShot& Shot : Shots)
		{
			PersonalUIWindows::CloseAll();
			D.Options = FPersonalUIDeskOptions();
			D.SetScreen(Screen, Step);
			PersonalUIWindows::Forget(WindowId);
			FPersonalUIWindowSaved Sized;
			Sized.bHasSize = true;
			Sized.InsideCss = FVector2D(InsideCss(*Shot.Model).X, double(Shot.HeightCss));
			D.SetSaved(WindowId, &Sized);
			PersonalUIWindows::Open(MakeSpec(*Shot.Model), SNew(SPersonalUIExamine).Model(*Shot.Model), EPersonalUIPressLook::Ready);
			D.MoveTo(WindowId, FIntPoint(M, M));
			Render(Root, Screen);
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const FIntRect Win = D.Rect(WindowId);
			const FRef Ref = LoadRef(Rects, Step, Shot.Name);
			const FIntPoint CanvasSize = Ref.bValid ? FIntPoint(FMath::RoundToInt(Ref.CW), FMath::RoundToInt(Ref.CH)) : Win.Size() + FIntPoint(2 * M, 2 * M);
			const FIntRect Canvas(Win.Min - FIntPoint(M, M), Win.Min - FIntPoint(M, M) + CanvasSize);
			const FPicture Client = Crop(Picture, Canvas);
			const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Shot.Name);
			SavePng(Base + TEXT(".png"), Client);
			PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Shot.Name, Client, Base);
			if (PersonalUIWholePicture::At(Step))
			{
				// Plan 48 fixes: no palette rectangles at this step.
				continue;
			}
			if (!Ref.bValid)
			{
				continue;
			}
			FPicture Reference;
			if (LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Shot.Name), Reference))
			{
				SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
				Summary.Add(FString::Printf(TEXT("%s | %d | mean difference %.1f"), Shot.Name, Step, MeanDifference(Reference, Client)));
			}
			const int32 Tol = Step == 100 ? 1 : 2;
			auto Check = [&](const FString& What, const FIntRect& Got, double X, double Y, double W2, double H2)
			{
				const FIntRect Local(Got.Min - Canvas.Min, Got.Max - Canvas.Min);
				const bool bOk = FMath::Abs(Local.Min.X - FMath::RoundToInt(X)) <= Tol && FMath::Abs(Local.Min.Y - FMath::RoundToInt(Y)) <= Tol
					&& FMath::Abs(Local.Width() - FMath::RoundToInt(W2)) <= Tol && FMath::Abs(Local.Height() - FMath::RoundToInt(H2)) <= Tol;
				const FString Line = FString::Printf(TEXT("%s: %s at %d,%d %dx%d, reference %.1f,%.1f %.1fx%.1f"), *At, *What, Local.Min.X, Local.Min.Y, Local.Width(), Local.Height(), X, Y, W2, H2);
				TestTrue(FString(Shot.Name) + TEXT(" ") + Line, bOk);
			};
			// The window, its Close, the body.
			Check(TEXT("window"), Win, Ref.WX, Ref.WY, Ref.WW, Ref.WH);
			const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(WindowId);
			for (const FRefPart& Part : Ref.Find(TEXT("ac-winbtn")))
			{
				if (Frame && Frame->GetWindow())
				{
					Check(TEXT("Close"), RectOf(Frame->GetWindow()->GetCloseButton()), Part.X, Part.Y, Part.W, Part.H);
				}
			}
			for (const FRefPart& Part : Ref.Find(TEXT("ac-panel__body")))
			{
				Check(TEXT("body"), D.BodyRect(WindowId), Part.X, Part.Y, Part.W, Part.H);
			}
			const TSharedPtr<SPersonalUIExamine> Content = Frame ? SPersonalUIExamine::FindIn(Frame->GetContent()) : nullptr;
			if (!TestTrue(At + TEXT(": the content"), Content.IsValid()))
			{
				continue;
			}
			// The rows: the label 8 in from the row's left, the value's right edge 8 in from the row's right.
			TMap<FString, int32> Seen;
			const TArray<FRefPart> Stats = Ref.Find(TEXT("ac-stat"));
			const TArray<FRefPart> Values = Ref.Find(TEXT("ac-stat__value"));
			for (int32 I = 0; I < Stats.Num(); ++I)
			{
				int32& N = Seen.FindOrAdd(Stats[I].Text);
				++N;
				const FString Key = N == 1 ? TEXT("row ") + Stats[I].Text : FString::Printf(TEXT("row %s %d"), *Stats[I].Text, N);
				const TSharedPtr<SWidget> Row = Content->GetPiece(Key);
				if (!TestTrue(FString::Printf(TEXT("%s: %s: the row '%s'"), *At, Shot.Name, *Key), Row.IsValid()))
				{
					continue;
				}
				// Long check fixes (plan 46, Examine_Margins_Line_Planned): the reference's row was 16 to 344 css px of the inside with the
				// label and value 8 in; now the label and the value are on the text's edges, 12 from the frame and 12 before the scrollbar's
				// place (14): 4 css px further left and 6 narrower than the old row.
				const double RowX = Stats[I].X - Css(4.f, Step), RowW = Stats[I].W - Css(6.f, Step);
				Check(TEXT("row '") + Key + TEXT("'"), RectOf(Row), RowX, Stats[I].Y, RowW, Stats[I].H);
				if (Values.IsValidIndex(I))
				{
					const FString VKey = TEXT("value") + Key.RightChop(3);
					const FIntRect V = RectOf(Content->GetPiece(VKey));
					TestTrue(FString::Printf(TEXT("%s: %s: '%s' right edge %d, the text's right edge %.1f"), *At, Shot.Name, *VKey, V.Max.X - Canvas.Min.X, RowX + RowW),
						FMath::Abs(V.Max.X - Canvas.Min.X - FMath::RoundToInt(RowX + RowW)) <= Tol);
				}
			}
			for (const FRefPart& Part : Ref.Find(TEXT("ac-rule")))
			{
				Check(TEXT("rule"), RectOf(Content->GetPiece(TEXT("rule"))), Part.X, Part.Y, Part.W, Part.H);
			}
			for (const FRefPart& Part : Ref.Find(TEXT("ac-scroll")))
			{
				if (Content->GetScrollBox() && Content->GetScrollBox()->GetBar())
				{
					// Plan 46: the scrollbar reaches down to the line in place of the box (12 css px further, less the line's 2).
					Check(TEXT("scrollbar"), RectOf(Content->GetScrollBox()->GetBar()), Part.X, Part.Y, Part.W, Part.H + (Ref.Find(TEXT("ac-input")).Num() ? Css(10.f, Step) : 0.0));
				}
			}
			for (const FRefPart& Part : Ref.Find(TEXT("ac-input")))
			{
				// Plan 46: no box; the inscription's area from frame to frame under the line, down to the inside's bottom.
				Check(TEXT("inscription"), RectOf(Content->GetPiece(TEXT("inscription"))), Part.X - Css(16.f, Step), Part.Y, Part.W + Css(32.f, Step), Part.H + Css(18.f, Step));
				Check(TEXT("inscription line"), RectOf(Content->GetPiece(TEXT("inscription line"))), Part.X - Css(16.f, Step), Part.Y - Css(2.f, Step), Part.W + Css(32.f, Step), Css(2.f, Step));
			}
		}
	}
	PersonalUIWindows::CloseAll();

	// The loot window: Loot_Chest and Loot_Menu.
	{
		FLootWorld W;
		const PersonalUILoot::FSource Src = W.Source();
		PersonalUILoot::SetSourceForTests(&Src);
		PersonalUIBackpack::SetSnapshotForTests(&W.Snapshot);
		ON_SCOPE_EXIT { PersonalUILoot::SetSourceForTests(nullptr); PersonalUIBackpack::SetSnapshotForTests(nullptr); PersonalUILoot::Reset(); };
		for (const int32 Step : PersonalUITestSteps::Steps())
		{
			const FString At = FString::Printf(TEXT("%d%%"), Step);
			PersonalUIScale::SetTestStep(Step);
			const FIntPoint Screen(Css(1100.f, Step), Css(500.f, Step));
			const int32 M = Css(48.f, Step);
			D.Options = FPersonalUIDeskOptions();
			D.SetScreen(Screen, Step);
			const TSharedRef<SWidget> Root = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
			for (const TCHAR* Name : {TEXT("Loot_Chest"), TEXT("Loot_Menu")})
			{
				PersonalUILoot::Reset();
				PersonalUIWindows::Forget(PersonalUILoot::WindowId);
				PersonalUILoot::Tick(0.f);
				D.MoveTo(PersonalUILoot::WindowId, FIntPoint(M, M));
				const bool bMenu = FString(Name) == TEXT("Loot_Menu");
				PersonalUILoot::Selection().Clear();
				if (bMenu)
				{
					PersonalUILoot::ItemClicked(0x7B000001, false, false);
					PersonalUILoot::ItemClicked(0x7B000003, true, false);
					PersonalUILoot::ItemClicked(0x7B000004, true, false);
				}
				else
				{
					PersonalUILoot::ItemClicked(0x7B000002, false, false);
				}
				Render(Root, Screen);
				const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(PersonalUILoot::WindowId);
				const TSharedPtr<SPersonalUILoot> Loot = Frame ? SPersonalUILoot::FindIn(Frame->GetContent()) : nullptr;
				if (!TestTrue(At + TEXT(": the loot window"), Loot.IsValid()))
				{
					continue;
				}
				const FIntRect Win = D.Rect(PersonalUILoot::WindowId);
				const FIntRect Canvas(Win.Min - FIntPoint(M, M), Win.Max + FIntPoint(M, M));
				if (bMenu)
				{
					const FRef Ref = LoadRef(Rects, Step, Name);
					const TArray<FRefPart> Menus = Ref.Find(TEXT("ac-menu"));
					const FVector2D MenuAt = Menus.Num() ? FVector2D(Canvas.Min) + FVector2D(Menus[0].X, Menus[0].Y) : FVector2D(Canvas.Min) + FVector2D(Css(230.f, Step), Css(136.f, Step));
					Loot->OpenMenu(0x7B000003, MenuAt);
					Render(Root, Screen);
					if (const TSharedPtr<SPersonalUIMenu> Menu = StaticCastSharedPtr<SPersonalUIMenu>(Loot->GetAnchor()->GetPopup()))
					{
						Menu->OpenSub(3);
					}
				}
				Render(Root, Screen);
				const FPicture Picture = Render(Root, Screen);
				const FRef Ref = LoadRef(Rects, Step, Name);
				const FIntRect RefCanvas = Ref.bValid ? FIntRect(Canvas.Min, Canvas.Min + FIntPoint(FMath::RoundToInt(Ref.CW), FMath::RoundToInt(Ref.CH))) : Canvas;
				const FPicture Client = Crop(Picture, RefCanvas);
				const FString Base = Out / FString::Printf(TEXT("%d/%s"), Step, Name);
				SavePng(Base + TEXT(".png"), Client);
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Name, Client, Base);
				if (PersonalUIWholePicture::At(Step))
				{
					// Plan 48 fixes: no palette rectangles at this step.
					continue;
				}
				if (!Ref.bValid)
				{
					continue;
				}
				FPicture Reference;
				if (LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Name), Reference))
				{
					SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
					Summary.Add(FString::Printf(TEXT("%s | %d | mean difference %.1f"), Name, Step, MeanDifference(Reference, Client)));
				}
				const int32 Tol = Step == 100 ? 1 : 2;
				auto Check = [&](const FString& What, const FIntRect& Got, const FRefPart& P)
				{
					const FIntRect Local(Got.Min - RefCanvas.Min, Got.Max - RefCanvas.Min);
					const bool bOk = FMath::Abs(Local.Min.X - FMath::RoundToInt(P.X)) <= Tol && FMath::Abs(Local.Min.Y - FMath::RoundToInt(P.Y)) <= Tol
						&& FMath::Abs(Local.Width() - FMath::RoundToInt(P.W)) <= Tol && FMath::Abs(Local.Height() - FMath::RoundToInt(P.H)) <= Tol;
					const FString Line = FString::Printf(TEXT("%s: %s: %s at %d,%d %dx%d, reference %.1f,%.1f %.1fx%.1f"), *At, Name, *What, Local.Min.X, Local.Min.Y, Local.Width(), Local.Height(), P.X, P.Y, P.W, P.H);
					TestTrue(Line, bOk);
				};
				FRefPart WinPart;
				WinPart.X = Ref.WX; WinPart.Y = Ref.WY; WinPart.W = Ref.WW; WinPart.H = Ref.WH;
				Check(TEXT("window"), Win, WinPart);
				for (const FRefPart& Part : Ref.Parts)
				{
					if (Part.Cls == TEXT("ac-winbtn"))
					{
						Check(TEXT("Close"), RectOf(Loot->GetCloseButton()), Part);
					}
				}
				// The top row (the container, then 10 pack places) and the item row's first slots.
				TArray<FRefPart> SlotParts = Ref.Parts.FilterByPredicate([](const FRefPart& P) { return P.Cls.StartsWith(TEXT("ac-slot")); });
				if (SlotParts.Num() >= 12)
				{
					Check(TEXT("the container's slot"), RectOf(Loot->GetContainerSlot()), SlotParts[0]);
					// Audit fixes 2 (gvbz, 2026-11-30): no tooltip on the container's picture and none on an empty pack place.
					TestTrue(At + TEXT("no tooltip on the container's picture"), Loot->GetContainerSlot() && Loot->GetContainerSlot()->GetTooltipTitle().IsEmpty());
					for (int32 I = 0; I < Loot->NumPackSlots(); ++I)
					{
						TestFalse(At + FString::Printf(TEXT("pack place %d has no empty-place tooltip"), I + 1), Loot->GetPackSlot(I)->GetTooltipTitle().ToString().Contains(TEXT("Empty")));
					}
					TestTrue(At + TEXT("the item row's bar is the chain bar"), Loot->GetScrollbar() && Loot->GetScrollbar()->IsChain());
					for (int32 I = 0; I < 10 && I < Loot->NumPackSlots(); ++I)
					{
						Check(FString::Printf(TEXT("pack place %d"), I + 1), RectOf(Loot->GetPackSlot(I)), SlotParts[1 + I]);
					}
					for (int32 I = 0; I < 5; ++I)
					{
						Check(FString::Printf(TEXT("item slot %d"), I + 1), RectOf(Loot->GetItemSlot(I)), SlotParts[11 + I]);
					}
				}
				if (bMenu)
				{
					const TArray<FRefPart> MenuParts = Ref.Find(TEXT("ac-menu"));
					const TSharedPtr<SPersonalUIMenu> Menu = StaticCastSharedPtr<SPersonalUIMenu>(Loot->GetAnchor()->GetPopup());
					if (Menu && MenuParts.Num() >= 2)
					{
						Check(TEXT("the menu"), RectOf(Menu), MenuParts[0]);
						if (Menu->GetSub())
						{
							// The shared menu opens a submenu flush against the menu (every window's menus); the reference draws it 3 px
							// further right. Kept as every other menu (a reference difference, in the report).
							FRefPart Sub = MenuParts[1];
							Sub.X -= 3.0 * Step / 100.0;
							Check(TEXT("Move to Pack's packs (the reference's 3 px gap left out)"), RectOf(Menu->GetSub()), Sub);
						}
					}
				}
				PersonalUILoot::Reset();
			}
		}
	}
	PersonalUIWindows::CloseAll();
	PersonalUIScale::SetTestStep(0);
	for (const FString& Line : Summary)
	{
		AddInfo(Line);
	}
	return true;
}
#endif
