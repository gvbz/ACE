#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "Brushes/SlateColorBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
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
#include "ACEDatSubsystem.h"
#include "ACEOpcodes.h"
#include "ACETypes.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIBarber.h"
#include "Personal/UI/PersonalUIChess.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIDatArt.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUILoot.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUISalvage.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerRow.h"
#include "Personal/UI/PersonalUIServerQuestions.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "ACESession.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITrade.h"
#include "Personal/UI/PersonalUIVendor.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, server windows run 2 (2026-11-30): run 1's fixes, the vendor, salvage, trade, barber and chess windows. No client:
 * made-up retail states through each window's source, a binder with no client for chess, the DAT's character creation for the barber.
 * Pictures (-RenderOffscreen) against Reference/<step>/<name>.png and serverwindows2_rects.json, strict at 100%.
 */
namespace PersonalUIServerWindows2Tests
{
	using FRetailVendor = FPersonalNewInterface::FRetailVendor;
	using EVendorAct = FPersonalNewInterface::EVendorAct;

	int32 Css(float V, int32 Step)
	{
		return PersonalUISizes::CssPx(V, Step);
	}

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

	/** The mean difference, leaving out the rectangles given (the areas gvbz leaves out of the comparison). */
	double MeanDifference(const FPicture& A, const FPicture& B, const TArray<FIntRect>& Skip = {})
	{
		double Sum = 0;
		int64 N = 0;
		for (int32 Y = 0; Y < FMath::Min(A.H, B.H); ++Y)
		{
			for (int32 X = 0; X < FMath::Min(A.W, B.W); ++X)
			{
				if (Skip.ContainsByPredicate([X, Y](const FIntRect& R) { return R.Contains(FIntPoint(X, Y)); }))
				{
					continue;
				}
				const FColor P = A.At(X, Y), Q = B.At(X, Y);
				Sum += (FMath::Abs(P.R - Q.R) + FMath::Abs(P.G - Q.G) + FMath::Abs(P.B - Q.B)) / 3.0;
				++N;
			}
		}
		return N ? Sum / N : 0.0;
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
		TArray<FRefPart> Starting(const FString& Cls) const
		{
			return Parts.FilterByPredicate([&Cls](const FRefPart& P) { return P.Cls.StartsWith(Cls); });
		}
	};

	TSharedPtr<FJsonObject> LoadRects()
	{
		FString Text;
		TSharedPtr<FJsonObject> Rects;
		if (ThemeDir().IsEmpty() || !FFileHelper::LoadFileToString(Text, *(ThemeDir() / TEXT("Reference/serverwindows2_rects.json")))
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

	/** A made-up world of objects (names, stacks, values) for the sources. */
	struct FObjects
	{
		TMap<int32, FACEWorldObject> Map;
		void Add(int32 Guid, const TCHAR* Name, int32 Stack = 1, int32 Value = 100, uint32 ItemType = 0x2000)
		{
			FACEWorldObject O;
			O.Guid = Guid;
			O.Name = Name;
			O.StackSize = Stack;
			O.Value = Value;
			O.ItemType = ItemType;
			Map.Add(Guid, O);
		}
		TFunction<bool(int32, FACEWorldObject&)> Fn()
		{
			return [this](int32 Guid, FACEWorldObject& Out) { const FACEWorldObject* O = Map.Find(Guid); if (O) Out = *O; return O != nullptr; };
		}
	};

	/** A made-up vendor: three stock items, a buy list, a sell list; every act recorded. */
	struct FVendorWorld
	{
		FRetailVendor V;
		FObjects Objects;
		TArray<FString> Acts;
		FVendorWorld()
		{
			V.Vendor = 0x7C000001;
			V.Filter = 1;
			V.Filters = {1, 10};
			V.Stock = {0x7D000001, 0x7D000002, 0x7D000003};
			V.SellRate = 1.f;
			V.BuyRate = 1.f;
			V.Funds = 2147483647;
			V.Pyreals = 0;
			Objects.Add(0x7D000001, TEXT("Book"), 1, 608);
			Objects.Add(0x7D000002, TEXT("Prismatic Taper"), 1, 10, 0x1000);
			Objects.Add(0x7D000003, TEXT("Parchment"), 1, 5);
			Objects.Add(0x80000101, TEXT("Wand"), 1, 200, 0x8000);
		}
		PersonalUIVendor::FSource Source()
		{
			PersonalUIVendor::FSource S;
			S.Read = [this](FRetailVendor& Out) { Out = V; return V.Vendor != 0; };
			S.Act = [this](EVendorAct Act, int32 A) { Acts.Add(FString::Printf(TEXT("%d:%d"), int32(Act), A)); };
			S.Object = Objects.Fn();
			S.Examine = [this](int32 Guid) { Acts.Add(FString::Printf(TEXT("examine:%d"), Guid)); };
			return S;
		}
	};

	FString ActText(EVendorAct Act, int32 A = 0)
	{
		return FString::Printf(TEXT("%d:%d"), int32(Act), A);
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Run 1's fixes

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServer2FixesTest, "ACE.Personal.UI.Server2.Fixes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServer2FixesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIExamine;
	// Fixed heights (the references'), the bottom edge, never shorter.
	FModel Spell;
	Spell.Kind = EKind::Spell;
	for (int32 I = 0; I < 120; ++I)
	{
		Spell.Description += TEXT("long text ");
	}
	FModel Player;
	Player.Kind = EKind::Player;
	FModel Creature;
	Creature.Kind = EKind::Creature;
	FModel Item;
	// 2026-11-30 (gvbz, audit): one height for all kinds; the bottom edge sizes it. Audit fixes 2: one width too (360).
	TestTrue(TEXT("one height: item"), InsideCss(Item).Equals(FVector2D(360.0, double(DefaultHeightCss))));
	TestTrue(TEXT("one height: spell, whatever its text"), InsideCss(Spell).Equals(FVector2D(360.0, double(DefaultHeightCss))));
	TestTrue(TEXT("one height: player"), InsideCss(Player).Equals(FVector2D(360.0, double(DefaultHeightCss))));
	TestTrue(TEXT("one height: creature"), InsideCss(Creature).Equals(FVector2D(360.0, double(DefaultHeightCss))));
	TestTrue(TEXT("a long spell's content is taller than its window (a scrollbar)"), ContentCss(Spell).Y > double(DefaultHeightCss));
	const FPersonalUIWindowSpec Spec = MakeSpec(Spell);
	TestEqual(TEXT("the bottom edge resizes it"), int32(Spec.Resize), int32(EPersonalUIResize::Bottom));
	TestTrue(TEXT("it can be dragged shorter, down to the least height"), Spec.MinInsideCss.Equals(FVector2D(360.0, double(MinHeightCss))));
	// The model's area: the inside's whole width, from under the header block (87). Audit fixes 2: down to the bottom of the window as it
	// opens, also in a taller window (the model keeps its size); the whole model is drawn inside it.
	for (const float Height : {DefaultHeightCss, 841.f})
	{
		const FBox2D M = ModelRectCss(Creature, Height);
		TestEqual(TEXT("model: the inside's width"), int32(FMath::RoundToInt(M.GetSize().X)), 360);
		TestEqual(TEXT("model: from under the header block"), int32(FMath::RoundToInt(M.Min.Y)), 87);
		TestEqual(TEXT("model: down to the opening height"), int32(FMath::RoundToInt(M.Max.Y)), int32(DefaultHeightCss));
	}
	// The full-page notice and the empty pack places.
	TestEqual(TEXT("the Spellbook's full-page notice"), FString(PersonalUISpells::PageFullNotice), FString(TEXT("No empty slots available.")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServer2ExamineLayoutTest, "ACE.Personal.UI.Server2.ExamineLayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServer2ExamineLayoutTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIExamine;
	using namespace PersonalUIServerWindows2Tests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer: skipped."));
		return true;
	}
	FDeskFixture Fixture(TEXT("Server2Examine"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FIntPoint Screen(1400, 1200);
	D.SetScreen(Screen, 100);
	const TSharedRef<SWidget> Root = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)] + SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
	// The signature: at the bottom right corner, under the inscription box (retail's ItemInscriptionSignatureText).
	FModel Item;
	Item.Kind = EKind::Item;
	Item.Title = TEXT("Wand");
	Item.bInscription = true;
	Item.Inscription = TEXT("Mine");
	Item.Scribe = TEXT("+Gvbz");
	PersonalUIWindows::Forget(WindowId);
	PersonalUIWindows::Open(MakeSpec(Item), SNew(SPersonalUIExamine).Model(Item));
	D.MoveTo(WindowId, FIntPoint(48, 48));
	Render(Root, Screen);
	TSharedPtr<SPersonalUIExamine> C = SPersonalUIExamine::FindIn(PersonalUIWindows::Find(WindowId)->GetContent());
	const FIntRect Box = RectOf(C->GetPiece(TEXT("inscription")));
	const FIntRect Sign = RectOf(C->GetPiece(TEXT("signature")));
	TestTrue(FString::Printf(TEXT("signature under the inscription box (box bottom %d, signature top %d)"), Box.Max.Y, Sign.Min.Y), Sign.Min.Y >= Box.Max.Y - 1);
	// Long check fixes (plan 46, Examine_Margins_Line_Planned): no inscription box. The title's line from frame to frame, the area under it
	// from frame to frame (its own scrollbar at the right, always drawn), the signature at the text's right edge (12 before the
	// scrollbar's place) under the area; the text, the labels and the values 12 from the frame and 12 before the scrollbar's place.
	const FIntRect Body = D.BodyRect(WindowId);
	const int32 TextRight = Body.Max.X - 14 - 12;
	TestEqual(TEXT("signature: its line ends at the text's right edge"), Sign.Max.X, TextRight);
	TestEqual(TEXT("the inscription's area from frame to frame (360)"), Box.Width(), 360);
	TestEqual(TEXT("the inscription's area 104 high with a signature"), Box.Height(), 104);
	TestEqual(TEXT("at the inside's left"), Box.Min.X - Body.Min.X, 0);
	TestEqual(TEXT("with a signature: 36 above the inside's foot"), Body.Max.Y - Box.Max.Y, 36);
	const FIntRect Line = RectOf(C->GetPiece(TEXT("inscription line")));
	TestTrue(FString::Printf(TEXT("the line on the area's top, from frame to frame (%d,%d %dx%d)"), Line.Min.X, Line.Min.Y, Line.Width(), Line.Height()),
		Line.Min.X == Body.Min.X && Line.Width() == 360 && Line.Height() == 2 && Line.Max.Y == Box.Min.Y);
	TestTrue(TEXT("the inscription's own scrollbar is drawn, also with nothing to scroll"), C->GetInscriptionBox()->GetAreaScroll().IsValid()
		&& C->GetInscriptionBox()->GetAreaScroll()->GetBar()->IsDrawn() && !C->GetInscriptionBox()->GetAreaScroll()->IsNeeded());
	TestTrue(TEXT("what scrolls reaches down to the line"), RectOf(C->GetScrollBox()).Max.Y == Line.Min.Y);
	TestTrue(TEXT("an item that fits has nothing to scroll"), C->GetScrollBox().IsValid() && !C->GetScrollBox()->IsNeeded());
	// Plan 46: an item's rows on the text's edges.
	{
		FModel Rows = Item;
		Rows.TopRows = {FRow{TEXT("Value"), TEXT("18,000")}, FRow{TEXT("Burden"), TEXT("350")}};
		Rows.Lines = {{TEXT("Set: Shou-jen Shozoku"), FLinearColor::White}};
		PersonalUIWindows::Forget(WindowId);
		PersonalUIWindows::Open(MakeSpec(Rows), SNew(SPersonalUIExamine).Model(Rows));
		D.MoveTo(WindowId, FIntPoint(48, 48));
		Render(Root, Screen);
		const TSharedPtr<SPersonalUIExamine> R = SPersonalUIExamine::FindIn(PersonalUIWindows::Find(WindowId)->GetContent());
		const FIntRect In = D.BodyRect(WindowId);
		const FIntRect Label = RectOf(R->GetPiece(TEXT("row Value"))), Value = RectOf(R->GetPiece(TEXT("value Value"))), Text = RectOf(R->GetPiece(TEXT("line 0")));
		TestTrue(FString::Printf(TEXT("Value: the label 12 from the frame (%d), the value's right edge 12 before the scrollbar's place (%d)"), Label.Min.X - In.Min.X, In.Max.X - 14 - Value.Max.X),
			Label.Min.X - In.Min.X == 12 && In.Max.X - 14 - Value.Max.X == 12);
		TestEqual(TEXT("the text starts where the labels start"), Text.Min.X, Label.Min.X);
		PersonalUIWindows::Close(WindowId);
		PersonalUIWindows::Open(MakeSpec(Item), SNew(SPersonalUIExamine).Model(Item));
		D.MoveTo(WindowId, FIntPoint(48, 48));
		Render(Root, Screen);
		C = SPersonalUIExamine::FindIn(PersonalUIWindows::Find(WindowId)->GetContent());
	}
	TestFalse(TEXT("no Inscription caption"), C->GetPiece(TEXT("inscription label")).IsValid());
	// Taller (the bottom edge): the inscription follows the bottom.
	FPersonalUIWindowSaved Saved;
	Saved.bHasSize = true;
	Saved.InsideCss = FVector2D(360.0, double(DefaultHeightCss) + 200.0);
	Saved.bHasPlace = false;
	D.SetSaved(WindowId, &Saved);
	D.MoveTo(WindowId, FIntPoint(48, 48));
	for (int32 I = 0; I < 3; ++I)
	{
		Render(Root, Screen);
	}
	C = SPersonalUIExamine::FindIn(PersonalUIWindows::Find(WindowId)->GetContent());
	const FIntRect TallBox = RectOf(C->GetPiece(TEXT("inscription")));
	TestEqual(TEXT("taller: the inscription moved down by the extra 200"), TallBox.Min.Y - Box.Min.Y, 200);
	TestEqual(TEXT("taller: the window's inside 200 taller"), D.InsidePx(WindowId).Y, int32(DefaultHeightCss) + 200);
	// A long spell at the one height: a scrollbar.
	FString Long;
	for (int32 I = 0; I < 300; ++I)
	{
		Long += TEXT("word ");
	}
	const FString NewLine = FString::Chr(TCHAR(10));
	FModel Spell = SpellModel(1, TEXT("Spell"), 0, FString(TEXT("War Magic")) + NewLine + TEXT("Difficulty: 1") + NewLine + NewLine + Long);
	PersonalUIWindows::Open(MakeSpec(Spell), SNew(SPersonalUIExamine).Model(Spell));
	D.SetSaved(WindowId, nullptr);
	for (int32 I = 0; I < 3; ++I)
	{
		Render(Root, Screen);
	}
	C = SPersonalUIExamine::FindIn(PersonalUIWindows::Find(WindowId)->GetContent());
	TestTrue(TEXT("a long spell: a scrollbar"), C->GetScrollBox().IsValid() && C->GetScrollBox()->IsNeeded());
	TestEqual(TEXT("a long spell: its window keeps the one height"), PersonalUIWindows::Desk().InsidePx(WindowId).Y, int32(DefaultHeightCss));
	PersonalUIWindows::CloseAll();
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Vendor

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServer2VendorTest, "ACE.Personal.UI.Server2.Vendor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServer2VendorTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIServerWindows2Tests;
	using namespace PersonalUIVendor;
	FDeskFixture Fixture(TEXT("Server2Vendor"));
	FVendorWorld W;
	const FSource Src = W.Source();
	SetSourceForTests(&Src);
	ON_SCOPE_EXIT { SetSourceForTests(nullptr); PersonalUIVendor::Reset(); };
	// The texts: the references' wording, retail's numbers.
	W.V.Selected = 0x7D000001;
	FTexts T = TextsFor(W.V, W.Objects.Fn());
	TestEqual(TEXT("Items: the name"), T.Name, FString(TEXT("Book")));
	TestEqual(TEXT("Items: retail's price line"), FString::Join(T.CostParts, TEXT("")), FString(TEXT("costs 608p (you have 2,147,483,647p)")));
	W.V.Amount = 3;
	TestEqual(TEXT("Items: the amount's price (3 at 608)"), TextsFor(W.V, W.Objects.Fn()).CostParts[1], FString(TEXT("1,824")));
	W.V.Page = 1;
	W.V.Buy = {{2, 0x7D000001}, {1, 0x7D000003}};
	T = TextsFor(W.V, W.Objects.Fn());
	TestEqual(TEXT("Buying: the count of the amounts and the worth"), FString::Join(T.LineOne, TEXT("")), FString(TEXT("Buying 3 items worth 1,221 Pyreals.")));
	TestEqual(TEXT("Buying: the money"), FString::Join(T.LineTwo, TEXT("")), FString(TEXT("You have 2,147,483,647 Pyreals.")));
	W.V.Page = 2;
	T = TextsFor(W.V, W.Objects.Fn());
	TestEqual(TEXT("Selling: nothing"), FString::Join(T.LineOne, TEXT("")), FString(TEXT("Selling 0 items worth 0 Pyreals.")));
	W.V.Sell = {{1, 0x80000101}};
	TestEqual(TEXT("Selling: the rows and what they bring"), FString::Join(TextsFor(W.V, W.Objects.Fn()).LineOne, TEXT("")), FString(TEXT("Selling 1 items worth 200 Pyreals.")));
	W.V.bAlternateCurrency = true;
	W.V.Currency = TEXT("Ancient Mattekar Claws");
	W.V.Page = 0;
	TestEqual(TEXT("another currency: retail's own text"), FString::Join(TextsFor(W.V, W.Objects.Fn()).CostParts, TEXT("")), FString(TEXT("This item costs 1,824 Ancient Mattekar Claws. You have 2,147,483,647")));
	W.V.bAlternateCurrency = false;
	W.V.Amount = 0;
	// The buttons not available.
	W.V.Page = 2;
	W.V.Sell.Reset();
	W.V.SellSelected = 0;
	for (const TPair<FString, bool>& B : ButtonsFor(W.V))
	{
		TestFalse(FString::Printf(TEXT("Selling, empty: %s not available"), *B.Key), B.Value);
	}
	W.V.Page = 0;
	W.V.Selected = 0x7D000001;
	TestTrue(TEXT("Items: Buy available with an item selected"), ButtonsFor(W.V)[0].Value);
	// The window: it opens with retail's vendor; the presses are retail's steps.
	PersonalUIVendor::Tick(0.f);
	TestTrue(TEXT("open: the window"), IsOpen() && PersonalUIWindows::IsOpen(WindowId));
	W.Acts.Reset();
	Press(TEXT("Buy"));
	Press(TEXT("Add to List"));
	PickTab(1);
	TestEqual(TEXT("Items: Buy, Add to List, the Buying tab"), W.Acts, TArray<FString>({ActText(EVendorAct::Buy), ActText(EVendorAct::AddToList), ActText(EVendorAct::Page, 1)}));
	W.V.Page = 1;
	W.V.Buy = {{2, 0x7D000001}};
	W.Acts.Reset();
	Press(TEXT("Buy"));
	Press(TEXT("Buy All"));
	Press(TEXT("Clear Item"));
	Press(TEXT("Clear List"));
	TestEqual(TEXT("Buying: Buy (the row), Buy All, Clear Item (Selected is in the list), Clear List"), W.Acts,
		TArray<FString>({ActText(EVendorAct::BuyRow), ActText(EVendorAct::BuyAll), ActText(EVendorAct::ClearItem), ActText(EVendorAct::ClearList)}));
	W.V.Page = 2;
	W.V.Sell = {{1, 0x80000101}};
	W.V.SellSelected = 0x80000101;
	W.Acts.Reset();
	Press(TEXT("Sell"));
	Press(TEXT("Sell All"));
	TestEqual(TEXT("Selling: Sell, Sell All"), W.Acts, TArray<FString>({ActText(EVendorAct::Sell), ActText(EVendorAct::SellAll)}));
	W.V.Sell.Reset();
	W.Acts.Reset();
	Press(TEXT("Sell All"));
	TestEqual(TEXT("Selling, empty: Sell All does nothing"), W.Acts.Num(), 0);
	// Clicks: a click selects, a double click is retail's (Items buys, Buying buys the row, Selling takes it out).
	W.Acts.Reset();
	ItemClicked(0x7D000002);
	ItemDoubleClicked(0x7D000002);
	TestEqual(TEXT("clicks: select, double"), W.Acts, TArray<FString>({ActText(EVendorAct::Select, 0x7D000002), ActText(EVendorAct::DoubleClick, 0x7D000002)}));
	// The amount box: retail's amount and limit; the box sets retail's amount.
	W.Acts.Reset();
	SetAmount(7);
	TestEqual(TEXT("amount: retail's amount set"), W.Acts, TArray<FString>({ActText(EVendorAct::Amount, 7)}));
	TestEqual(TEXT("amount: a text past the limit is the limit"), SPersonalUIAmountBox::ParseAmount(TEXT("999"), 50, 3), 50);
	TestEqual(TEXT("amount: a wrong text keeps the last"), SPersonalUIAmountBox::ParseAmount(TEXT("abc"), 50, 3), 3);
	TestEqual(TEXT("amount: at least one"), SPersonalUIAmountBox::ParseAmount(TEXT("0"), 50, 3), 1);
	// Drags: out of the sell list (let go elsewhere: taken out; on the window: nothing); into the window: the sell list.
	using namespace PersonalUIBackpack;
	W.Acts.Reset();
	FDropTarget Elsewhere;
	Elsewhere.Kind = EDropKind::PackSlot;
	SellRowDropped(0x80000101, Elsewhere);
	FDropTarget OnIt;
	OnIt.Kind = EDropKind::Retail;
	OnIt.RetailKind = ERetailKind::VendorSell;
	OnIt.bOwnWindow = true;
	SellRowDropped(0x80000101, OnIt);
	TestEqual(TEXT("drag out: taken out once"), W.Acts, TArray<FString>({ActText(EVendorAct::RemoveSell, 0x80000101)}));
	FPersonalUIBackpackSnapshot S;
	S.bValid = true;
	S.PlayerGuid = 0x50000001;
	FPersonalUIBackpackPack Main;
	Main.Guid = 0x50000001;
	Main.bMain = true;
	Main.Slots = 102;
	FPersonalUIBackpackItem A, B;
	A.Guid = 0x80000101;
	B.Guid = 0x80000102;
	Main.Items = {A, B};
	FPersonalUIBackpackPack Side;
	Side.Guid = 0x80000200;
	Side.Slots = 24;
	FPersonalUIBackpackItem C;
	C.Guid = 0x80000201;
	Side.Items = {C};
	S.Packs = {Main, Side};
	const FDropPlan One = PlanDrop(S, {int32(0x80000101)}, OnIt, FItemFacts());
	TestTrue(TEXT("drop one: SellAdd (own steps, not retail's drop)"), One.Steps.Num() == 1 && One.Steps[0].Kind == EStepKind::SellAdd);
	const FDropPlan Two = PlanDrop(S, {int32(0x80000101), int32(0x80000102)}, OnIt, FItemFacts());
	TestEqual(TEXT("drop several: one SellAdd each"), Two.Steps.Num(), 2);
	const FPackDropPlan Pack = PlanPackDrop(S, FOpenPacks(), 0x80000200, OnIt, FItemFacts());
	TestTrue(TEXT("drop a pack: retail's own add of the pack"), Pack.Kind == EPackDrop::Contents && Pack.Plan.Steps.Num() == 1 && Pack.Plan.Steps[0].Item == 0x80000200 && Pack.Plan.Steps[0].Kind == EStepKind::SellAdd);
	// Closes: its own close is retail's (the server told); retail's close takes the window.
	W.Acts.Reset();
	CloseByPlayer(TEXT("test"));
	TestEqual(TEXT("close: retail's close"), W.Acts, TArray<FString>({ActText(EVendorAct::Close)}));
	TestFalse(TEXT("close: the window gone"), PersonalUIWindows::IsOpen(WindowId));
	PersonalUIVendor::Tick(0.f);
	TestTrue(TEXT("again (retail still open)"), IsOpen());
	W.V.Vendor = 0;
	PersonalUIVendor::Tick(0.f);
	TestFalse(TEXT("retail's close: the window follows"), IsOpen() || PersonalUIWindows::IsOpen(WindowId));
	// Escape closes it through retail's close.
	W.V.Vendor = 0x7C000001;
	PersonalUIVendor::Tick(0.f);
	W.Acts.Reset();
	FPersonalNewInterface::HandleEscape(false);
	TestEqual(TEXT("Escape: retail's close"), W.Acts, TArray<FString>({ActText(EVendorAct::Close)}));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Salvage and trade

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServer2SalvageTradeTest, "ACE.Personal.UI.Server2.SalvageTrade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServer2SalvageTradeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIServerWindows2Tests;
	using namespace PersonalUIBackpack;
	using ESalvageAct = FPersonalNewInterface::ESalvageAct;
	using ETradeAct = FPersonalNewInterface::ETradeAct;
	FDeskFixture Fixture(TEXT("Server2SalvageTrade"));
	// Salvage.
	FPersonalNewInterface::FRetailSalvage Salvage;
	Salvage.Tool = 0x7E000001;
	TArray<FString> Acts;
	PersonalUISalvage::FSource SS;
	SS.Read = [&Salvage](FPersonalNewInterface::FRetailSalvage& Out) { Out = Salvage; return Salvage.Tool != 0; };
	SS.Act = [&Acts, &Salvage](ESalvageAct Act, int32 A)
	{
		Acts.Add(FString::Printf(TEXT("%d:%d"), int32(Act), A));
		if (Act == ESalvageAct::Remove) Salvage.Queue.Remove(A);
		return true;
	};
	FObjects Objects;
	Objects.Add(0x80000301, TEXT("Sword"));
	SS.Object = Objects.Fn();
	PersonalUISalvage::SetSourceForTests(&SS);
	ON_SCOPE_EXIT { PersonalUISalvage::SetSourceForTests(nullptr); PersonalUISalvage::Reset(); };
	PersonalUISalvage::Tick(0.f);
	TestTrue(TEXT("salvage: open with the Ust"), PersonalUISalvage::IsOpen());
	PersonalUISalvage::PressSalvage();
	TestEqual(TEXT("salvage: Salvage does nothing while empty"), Acts.Num(), 0);
	Salvage.Queue = {int32(0x80000301)};
	PersonalUISalvage::PressSalvage();
	PersonalUISalvage::ItemDoubleClicked(0x80000301);
	TestEqual(TEXT("salvage: Salvage, then a double click takes it out"), Acts,
		TArray<FString>({FString::Printf(TEXT("%d:0"), int32(ESalvageAct::Salvage)), FString::Printf(TEXT("%d:%d"), int32(ESalvageAct::Remove), 0x80000301)}));
	Salvage.Queue = {int32(0x80000301)};
	Acts.Reset();
	FDropTarget Out;
	Out.Kind = EDropKind::PackSlot;
	PersonalUISalvage::RowDropped(0x80000301, Out);
	TestEqual(TEXT("salvage: dragged out: taken out"), Acts, TArray<FString>({FString::Printf(TEXT("%d:%d"), int32(ESalvageAct::Remove), 0x80000301)}));
	FPersonalUIBackpackSnapshot S;
	S.bValid = true;
	S.PlayerGuid = 0x50000001;
	FPersonalUIBackpackPack Main;
	Main.Guid = 0x50000001;
	Main.bMain = true;
	Main.Slots = 102;
	FPersonalUIBackpackItem I1;
	I1.Guid = 0x80000301;
	Main.Items = {I1};
	FPersonalUIBackpackPack Side;
	Side.Guid = 0x80000400;
	Side.Slots = 24;
	FPersonalUIBackpackItem I2;
	I2.Guid = 0x80000401;
	Side.Items = {I2};
	S.Packs = {Main, Side};
	FDropTarget OnSalvage;
	OnSalvage.Kind = EDropKind::Retail;
	OnSalvage.RetailKind = ERetailKind::Salvage;
	OnSalvage.bOwnWindow = true;
	const FDropPlan Drop = PlanDrop(S, {int32(0x80000301)}, OnSalvage, FItemFacts());
	TestTrue(TEXT("salvage: a drop adds by retail's own step (today nothing happened)"), Drop.Steps.Num() == 1 && Drop.Steps[0].Kind == EStepKind::SalvageAdd);
	const FPackDropPlan PackDrop = PlanPackDrop(S, FOpenPacks(), 0x80000400, OnSalvage, FItemFacts());
	TestTrue(TEXT("salvage: a pack: retail's add of the pack (its items)"), PackDrop.Plan.Steps.Num() == 1 && PackDrop.Plan.Steps[0].Item == 0x80000400);
	Acts.Reset();
	PersonalUISalvage::CloseByPlayer(TEXT("test"));
	TestEqual(TEXT("salvage: close is retail's"), Acts, TArray<FString>({FString::Printf(TEXT("%d:0"), int32(ESalvageAct::Close))}));

	// Trade.
	FPersonalNewInterface::FRetailTrade Trade;
	Trade.bOpen = true;
	Trade.Partner = 0x50000002;
	Trade.PartnerName = TEXT("+Testgoon");
	TArray<FString> TActs;
	PersonalUITrade::FSource TS;
	TS.Read = [&Trade](FPersonalNewInterface::FRetailTrade& O) { O = Trade; return Trade.bOpen; };
	TS.Act = [&TActs](ETradeAct Act, int32 A) { TActs.Add(FString::Printf(TEXT("%d:%d"), int32(Act), A)); };
	TS.Object = Objects.Fn();
	PersonalUITrade::SetSourceForTests(&TS);
	ON_SCOPE_EXIT { PersonalUITrade::SetSourceForTests(nullptr); PersonalUITrade::Reset(); };
	PersonalUITrade::Tick(0.f);
	TestTrue(TEXT("trade: open"), PersonalUITrade::IsOpen());
	PersonalUITrade::PressTrade();
	PersonalUITrade::PressClearAll();
	PersonalUITrade::CloseByPlayer(TEXT("test"));
	TestEqual(TEXT("trade: Trade, Clear All, the close (retail's steps; the server told)"), TActs,
		TArray<FString>({FString::Printf(TEXT("%d:0"), int32(ETradeAct::Trade)), FString::Printf(TEXT("%d:0"), int32(ETradeAct::ClearAll)), FString::Printf(TEXT("%d:0"), int32(ETradeAct::Close))}));
	FDropTarget OnTrade;
	OnTrade.Kind = EDropKind::Retail;
	OnTrade.RetailKind = ERetailKind::Trade;
	OnTrade.bOwnWindow = true;
	const FDropPlan TradeDrop = PlanDrop(S, {int32(0x80000301)}, OnTrade, FItemFacts());
	TestTrue(TEXT("trade: one item dropped: offered by own steps"), TradeDrop.Steps.Num() == 1 && TradeDrop.Steps[0].Kind == EStepKind::TradeAdd);
	// The offered mark: the Backpack's item gets retail's offered overlay.
	PersonalUIBackpack::SetOfferedSource([](int32 Guid) { return Guid == 0x80000301; });
	FACEWorldObject Obj;
	Obj.Guid = 0x80000301;
	Obj.Name = TEXT("Sword");
	TestTrue(TEXT("offered mark: an offered item"), PersonalUIBackpack::ItemFromObject(Obj).bOffered);
	Obj.Guid = 0x80000302;
	TestFalse(TEXT("offered mark: another item"), PersonalUIBackpack::ItemFromObject(Obj).bOffered);
	PersonalUIBackpack::SetOfferedSource(nullptr);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Barber

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServer2BarberTest, "ACE.Personal.UI.Server2.Barber",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServer2BarberTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBarber;
	using namespace PersonalUIServerWindows2Tests;
	auto* GI = NewObject<UGameInstance>();
	auto* Dat = NewObject<UACEDatSubsystem>(GI);
	if (!TestTrue(TEXT("Retail DAT files"), Dat->LoadDatDirectory(ACETestDatDirectory())) || !Dat->GetPortalDat())
	{
		return false;
	}
	// 2026-11-30 (gvbz, audit): the controls are retail's own pictures, read from the DAT.
	PersonalUIDatArt::SetResolverForTests(Dat->GetTextureResolver());
	ON_SCOPE_EXIT { PersonalUIDatArt::SetResolverForTests(nullptr); Dat->Deinitialize(); };
	FDeskFixture Fixture(TEXT("Server2Barber"));
	// A Shadowbound male's barber (as +Gvbz), from the model's own profile.
	FACECharacterCreation Base;
	FString Error;
	if (!TestTrue(TEXT("the character creation data"), Base.Load(*Dat->GetPortalDat(), Error)))
	{
		return false;
	}
	Base.SelectHeritage(10);
	Base.SelectSex(1);
	const FACEBarberProfile Profile = Base.MakeBarberProfile();
	bool bOpen = true;
	TArray<FACEBarberProfile> Sent;
	FTestEnv Env;
	Env.Read = [&](FACEBarberProfile& P, uint32& H, uint32& G, uint32& R) { P = Profile; H = 10; G = 1; R = 1; return bOpen; };
	Env.Finish = [&](const FACEBarberProfile& P) { Sent.Add(P); bOpen = false; return true; };
	Env.Load = [&](FACECharacterCreation& Model, FACECharacterCreation& Strings)
	{
		FString E;
		const bool bOk = Model.Load(*Dat->GetPortalDat(), E);
		Strings.LoadStrings(Dat->GetDatDirectory(), 0x23000001);
		return bOk;
	};
	SetEnvForTests(&Env);
	ON_SCOPE_EXIT { SetEnvForTests(nullptr); PersonalUIBarber::Reset(); };
	PersonalUIBarber::Tick(0.f);
	if (!TestTrue(TEXT("open: the window with the session's barber"), IsOpen() && PersonalUIWindows::IsOpen(WindowId)))
	{
		return false;
	}
	FEditor& E = Editor();
	// The drawing: the controls box is dark (a fill's color is MakeBox's tint; a colored brush alone drew it white in game).
	if (!GUsingNullRHI && FApp::CanEverRender())
	{
		PersonalUIScale::SetTestStep(100);
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		const FIntPoint Screen(700, 600);
		D.SetScreen(Screen, 100);
		const TSharedRef<SWidget> Root = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)] + SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		D.MoveTo(WindowId, FIntPoint(40, 40));
		// Built again at 100% (the window was opened before the step was set here).
		if (const TSharedPtr<SPersonalUIBarber> Opened = SPersonalUIBarber::FindIn(PersonalUIWindows::Find(WindowId)->GetContent()))
		{
			Opened->Refresh(true);
		}
		Render(Root, Screen);
		const FPicture Picture = Render(Root, Screen);
		const TSharedPtr<SPersonalUIBarber> C = SPersonalUIBarber::FindIn(PersonalUIWindows::Find(WindowId)->GetContent());
		const FIntRect Box = RectOf(C ? C->GetPiece(TEXT("controls box")) : nullptr);
		const FColor Mid = Picture.At(Box.Min.X + 4, Box.Max.Y - 4);
		TestTrue(FString::Printf(TEXT("the controls box is dark (%d,%d,%d at its bottom left)"), Mid.R, Mid.G, Mid.B), Box.Width() > 0 && Mid.R < 90 && Mid.G < 90 && Mid.B < 90);
		// 2026-11-30 (gvbz, audit): retail's pictures for the controls. The ones drawn (from the game's art), the picture and its pair.
		TArray<FString> Ids;
		for (const uint32 Id : PersonalUIDatArt::Loaded())
		{
			Ids.Add(FString::Printf(TEXT("0x%08X"), Id));
		}
		AddInfo(TEXT("Barber: the DAT pictures drawn: ") + FString::Join(Ids, TEXT(", ")));
		AddInfo(FString::Printf(TEXT("Barber: the DAT's map 0x25000010: spot 0x1000000D = 0x%08X, disk 0x1000000E = 0x%08X, empty spot 0x1000000F = 0x%08X, disk with no shade 0x10000010 = 0x%08X"),
			E.Model.MappedAsset(0x25000010, 0x1000000D), E.Model.MappedAsset(0x25000010, 0x1000000E), E.Model.MappedAsset(0x25000010, 0x1000000F), E.Model.MappedAsset(0x25000010, 0x10000010)));
		for (const uint32 Id : {0x06004C8Fu, 0x06004C92u, 0x06004C91u, 0x06005F13u, 0x06004D51u, 0x06004D53u, 0x06004D44u})
		{
			TestTrue(FString::Printf(TEXT("retail's picture 0x%08X is drawn"), Id), PersonalUIDatArt::Loaded().Contains(Id));
		}
		for (const TCHAR* Name : {TEXT("Hair Style left"), TEXT("Hair Style right"), TEXT("Skin left"), TEXT("Skin right"), TEXT("turn left"), TEXT("turn right"), TEXT("colors")})
		{
			TestTrue(FString::Printf(TEXT("the piece %s"), Name), C && C->GetPiece(Name).IsValid());
		}
		if (C)
		{
			const FIntRect Arrow = RectOf(C->GetPiece(TEXT("Hair Style left"))), Turn = RectOf(C->GetPiece(TEXT("turn left"))), Wheel = RectOf(C->GetPiece(TEXT("colors")));
			TestTrue(FString::Printf(TEXT("a row's arrow at retail's size, 47 by 44 (%d by %d)"), Arrow.Width(), Arrow.Height()), Arrow.Width() == 47 && Arrow.Height() == 44);
			TestTrue(FString::Printf(TEXT("a rotate arrow at retail's size, 60 by 54 (%d by %d)"), Turn.Width(), Turn.Height()), Turn.Width() == 60 && Turn.Height() == 54);
			// Audit fixes 2 (gvbz, 2026-11-30): what the two rotate arrows do is swapped; their places stay (the left one at the left).
			TestTrue(TEXT("the rotate arrows' turns are swapped: the left one 1, the right one -1"), PersonalUIBarber::TurnOfButton(true) == 1 && PersonalUIBarber::TurnOfButton(false) == -1);
			TestTrue(TEXT("the left rotate arrow is still at the left"), Turn.Max.X <= RectOf(C->GetPiece(TEXT("turn right"))).Min.X);
			TestTrue(FString::Printf(TEXT("the color wheel at retail's size, 200 by 204, inside the controls box (%d by %d)"), Wheel.Width(), Wheel.Height()),
				Wheel.Width() == 200 && Wheel.Height() == 204 && Wheel.Min.X >= Box.Min.X && Wheel.Max.X <= Box.Max.X && Wheel.Max.Y <= Box.Max.Y);
			// The skin's row cannot change: its arrows take no press.
			TestFalse(TEXT("the skin row's arrows take no press"), C->GetPiece(TEXT("Skin left"))->GetVisibility().IsHitTestVisible());
			TestTrue(TEXT("a changing row's arrows take the press"), C->GetPiece(TEXT("Hair Style left"))->GetVisibility().IsHitTestVisible());
		}
		const FIntRect Win = D.Rect(WindowId);
		const FPicture Client = Crop(Picture, FIntRect(Win.Min - FIntPoint(40, 40), Win.Max + FIntPoint(40, 40)));
		const FString PicturePath = PictureDir() / TEXT("ServerWindows2/100/Barber");
		SavePng(PicturePath + TEXT(".png"), Client);
		FPicture Reference;
		if (!ThemeDir().IsEmpty() && LoadPng(ThemeDir() / TEXT("Reference/100/Barber.png"), Reference))
		{
			SavePng(PicturePath + TEXT("_pair.png"), Pair(Reference, Client));
			AddInfo(FString::Printf(TEXT("Barber | 100 | mean difference %.1f (the controls are retail's pictures now: expected to differ)"), MeanDifference(Reference, Client)));
		}
	}
	TestTrue(TEXT("the heritage's option (Suppress Crown)"), HasOption(E));
	TestTrue(TEXT("rows: Hair Style, Eyes, Nose, Mouth"), RowLabels(E).Num() == 4);
	// Every control: the four spins (the colors follow the field), the colors, the shade, the option, turning, zoom.
	const FACECGSelection Before = E.Model.Selection;
	Spin(E, 0, 1);
	TestTrue(TEXT("hair style: the next"), E.Model.Selection.HairStyle != Before.HairStyle || E.Model.Sex()->Hair.Num() <= 1);
	TestEqual(TEXT("hair style: the spots show the hair colors"), E.ColorField, 0);
	Spin(E, 1, -1);
	TestEqual(TEXT("eyes: the spots show the eye colors"), E.ColorField, 1);
	TestTrue(TEXT("eyes: no shade"), ShadeOf(E) < 0.0);
	PickColor(E, 1);
	TestEqual(TEXT("eyes: an eye color picked"), int32(E.Model.Selection.EyeColor), FMath::Min(1, E.Model.Sex()->EyeColors.Num() - 1));
	Spin(E, 2, 1);
	Spin(E, 3, 1);
	E.ColorField = 4;
	SetShade(E, 0.25);
	TestEqual(TEXT("skin: its shade"), E.Model.Selection.SkinHue, 0.25);
	E.ColorField = 0;
	SetShade(E, 0.75);
	TestEqual(TEXT("hair: its shade"), E.Model.Selection.HairHue, 0.75);
	TestTrue(TEXT("hair: its colors (spots)"), SpotColors(E).Num() > 0);
	// Cancel sends the unchanged values (the server clears its barber state); Apply sends the edit.
	const FACEBarberProfile Unchanged = CancelProfile(E);
	bool bSame = true;
	for (int32 I = 0; I < FACEBarberProfile::Count; ++I)
	{
		bSame &= Unchanged.Values[I] == Profile.Values[I];
	}
	TestTrue(TEXT("Cancel: the profile the server sent, unchanged"), bSame);
	const FACEBarberProfile Edited = ApplyProfile(E);
	bool bDiffers = false;
	for (int32 I = 0; I < FACEBarberProfile::Count; ++I)
	{
		bDiffers |= Edited.Values[I] != Profile.Values[I];
	}
	TestTrue(TEXT("Apply: the edit differs"), bDiffers);
	Apply();
	TestTrue(TEXT("Apply: FinishBarber with the edit"), Sent.Num() == 1 && Sent[0].Values[FACEBarberProfile::HairPalette] == Edited.Values[FACEBarberProfile::HairPalette]);
	TestFalse(TEXT("Apply: closed"), IsOpen() || PersonalUIWindows::IsOpen(WindowId));
	// Escape (and the close) are Cancel.
	bOpen = true;
	Sent.Reset();
	PersonalUIBarber::Tick(0.f);
	FPersonalNewInterface::HandleEscape(false);
	TestTrue(TEXT("Escape: Cancel's FinishBarber (unchanged values)"), Sent.Num() == 1 && Sent[0].Values[FACEBarberProfile::HairPalette] == Profile.Values[FACEBarberProfile::HairPalette]);
	// The switch closes it (as Cancel).
	bOpen = true;
	Sent.Reset();
	PersonalUIBarber::Tick(0.f);
	OnInterfaceSwitched();
	TestTrue(TEXT("switch: closed, the server told"), !IsOpen() && Sent.Num() == 1);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Chess

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServer2ChessTest, "ACE.Personal.UI.Server2.Chess",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServer2ChessTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChess;
	using FRetailChess = FPersonalNewInterface::FRetailChess;
	using EChessAct = FPersonalNewInterface::EChessAct;
	// The board as retail turns it.
	TestEqual(TEXT("white: a1 at the bottom left"), SquareAt(0, 7, 0), FIntPoint(0, 0));
	TestEqual(TEXT("black: h8 at the bottom left"), SquareAt(0, 7, 1), FIntPoint(7, 7));
	TestEqual(TEXT("files for white: A at the left"), FileLabel(0, 0), FString(TEXT("A")));
	TestEqual(TEXT("files for black: H at the left"), FileLabel(0, 1), FString(TEXT("H")));
	TestEqual(TEXT("ranks for white: 8 at the top"), RankLabel(0, 0), FString(TEXT("8")));
	TestEqual(TEXT("ranks for black: 1 at the top"), RankLabel(0, 1), FString(TEXT("1")));
	TestEqual(TEXT("glyphs: the white king"), PieceGlyph(6), FString::Chr(TCHAR(0x2654)));
	TestEqual(TEXT("glyphs: the black pawn"), PieceGlyph(-1), FString::Chr(TCHAR(0x265F)));
	// The board from retail's events, through retail's binder (no client: nothing is sent).
	UACEUIGameplayBinder* Binder = NewObject<UACEUIGameplayBinder>();
	FACEChessEvent Join;
	Join.EventType = ACEGameEvent::ChessJoinGameResponse;
	Join.BoardGuid = 0x7F000001;
	Join.Value = 1;
	FPersonalNewInterface::HandleRetailChessEventForTests(Binder, Join);
	FRetailChess V;
	FPersonalNewInterface::ReadRetailChess(Binder, V);
	TestTrue(TEXT("join: active as black, the board set up"), V.bActive && V.MyColor == 1 && V.Squares.Num() == 64 && V.Squares[0] == 4 && V.Squares[63] == -4);
	FACEChessEvent Start;
	Start.EventType = ACEGameEvent::ChessStartGame;
	Start.BoardGuid = 0x7F000001;
	Start.Value = 0;
	FPersonalNewInterface::HandleRetailChessEventForTests(Binder, Start);
	// The opponent moves e2-e4; then it is black's turn.
	FACEChessEvent Move;
	Move.EventType = ACEGameEvent::ChessOpponentTurn;
	Move.BoardGuid = 0x7F000001;
	Move.Value = 0;
	Move.MoveType = 5;
	Move.FromX = 4; Move.FromY = 1; Move.ToX = 4; Move.ToY = 3;
	FPersonalNewInterface::HandleRetailChessEventForTests(Binder, Move);
	FPersonalNewInterface::ReadRetailChess(Binder, V);
	TestTrue(TEXT("opponent's move: e4 holds the white pawn, black to move"), V.Squares[3 * 8 + 4] == 1 && V.Squares[1 * 8 + 4] == 0 && V.TurnColor == 1);
	// A click on the piece, then on the square (retail's rules: selection on an own piece; a click on it again clears it).
	FPersonalNewInterface::RetailChessAct(Binder, EChessAct::Square, 4, 6);
	FPersonalNewInterface::ReadRetailChess(Binder, V);
	TestTrue(TEXT("click: e7 selected"), V.SelX == 4 && V.SelY == 6);
	FPersonalNewInterface::RetailChessAct(Binder, EChessAct::Square, 4, 6);
	FPersonalNewInterface::ReadRetailChess(Binder, V);
	TestTrue(TEXT("click again: cleared"), V.SelX == -1);
	FPersonalNewInterface::RetailChessAct(Binder, EChessAct::Square, 4, 3);
	FPersonalNewInterface::ReadRetailChess(Binder, V);
	TestTrue(TEXT("click on the opponent's piece with nothing selected: nothing"), V.SelX == -1);
	// The window's click maps the square as the board is turned (black at the bottom).
	{
		PersonalUIServerWindows2Tests::FDeskFixture Fixture(TEXT("Server2Chess"));
		FRetailChess State = V;
		TArray<FString> Acts;
		FSource Src;
		Src.Read = [&State](FRetailChess& Out) { Out = State; return true; };
		Src.Act = [&Acts](EChessAct Act, int32 A, int32 B) { Acts.Add(FString::Printf(TEXT("%d:%d,%d"), int32(Act), A, B)); };
		SetSourceForTests(&Src);
		ON_SCOPE_EXIT { SetSourceForTests(nullptr); PersonalUIChess::Reset(); };
		Open(TEXT("test"));
		TestTrue(TEXT("window: open"), IsOpen() && PersonalUIWindows::IsOpen(WindowId));
		SquareClicked(3, 1);
		PressResign();
		PressStalemate();
		TestEqual(TEXT("window: the square under column 3, row 1 for black is e2; Resign; Stalemate"), Acts,
			TArray<FString>({FString::Printf(TEXT("%d:4,1"), int32(EChessAct::Square)), FString::Printf(TEXT("%d:0,0"), int32(EChessAct::Resign)), FString::Printf(TEXT("%d:0,0"), int32(EChessAct::Stalemate))}));
		FPersonalNewInterface::HandleEscape(false);
		TestFalse(TEXT("Escape: the window closes (the game goes on)"), PersonalUIWindows::IsOpen(WindowId));
		Open(TEXT("test"));
		OnInterfaceSwitched();
		TestFalse(TEXT("switch: closed at the switch"), IsOpen() || PersonalUIWindows::IsOpen(WindowId));
	}
	// Resign: retail's question (its confirmation box; with the new interface on the new question window asks it, run 1).
	{
		const TSharedRef<FACESession> Session = MakeShared<FACESession>();
		FPersonalNewInterface::SetInWorldForTests(*Session, 0x50000001);
		FPersonalNewInterface::SetServerSessionForTests(Session);
		FPersonalNewInterface::SetActive(true);
		TArray<FString> Asked;
		PersonalUIServerQuestions::SetAskForTests([&Asked](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)>) { Asked.Add(Form.Text); return true; });
		ON_SCOPE_EXIT { PersonalUIServerQuestions::SetAskForTests(nullptr); FPersonalNewInterface::SetServerSessionForTests(nullptr); FPersonalNewInterface::SetActive(false); PersonalUIServerQuestions::Reset(); };
		FPersonalNewInterface::RetailChessAct(Binder, EChessAct::Resign);
		TestTrue(TEXT("Resign: retail's question asked in the new question window"), FPersonalNewInterface::IsChessResignQuestionForTests(Binder)
			&& Asked == TArray<FString>({TEXT("Are you sure you want to resign this game?")}));
	}
	// A refusal: the move answered "invalid" clears the waiting move (retail's message).
	FACEChessEvent Over;
	Over.EventType = ACEGameEvent::ChessGameOver;
	Over.BoardGuid = 0x7F000001;
	Over.Value = 0;
	FPersonalNewInterface::HandleRetailChessEventForTests(Binder, Over);
	FPersonalNewInterface::ReadRetailChess(Binder, V);
	TestFalse(TEXT("game over: not in a game"), V.bActive);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Mouse look for each

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServer2MouseLookTest, "ACE.Personal.UI.Server2.MouseLook",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServer2MouseLookTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIServerWindows;
	using namespace PersonalUIServerWindows2Tests;
	FDeskFixture Fixture(TEXT("Server2MouseLook"));
	bool bActive = true, bToggled = true;
	FMouseLookEnv Env;
	Env.Get = [&](bool& T) { T = bToggled; return bActive; };
	Env.Set = [&](bool A, bool T) { bActive = A; bToggled = T; };
	SetMouseLookEnvForTests(&Env);
	ON_SCOPE_EXIT { SetMouseLookEnvForTests(nullptr); };
	// The vendor ends it on open and gives it back on close (it was toggled).
	FVendorWorld W;
	const PersonalUIVendor::FSource Src = W.Source();
	PersonalUIVendor::SetSourceForTests(&Src);
	PersonalUIVendor::Tick(0.f);
	TestFalse(TEXT("vendor: ended on open"), bActive);
	W.V.Vendor = 0;
	PersonalUIVendor::Tick(0.f);
	TestTrue(TEXT("vendor: back on close"), bActive);
	PersonalUIVendor::SetSourceForTests(nullptr);
	// Chess: the same.
	FPersonalNewInterface::FRetailChess State;
	PersonalUIChess::FSource CS;
	CS.Read = [&State](FPersonalNewInterface::FRetailChess& Out) { Out = State; return true; };
	PersonalUIChess::SetSourceForTests(&CS);
	PersonalUIChess::Open(TEXT("test"));
	TestFalse(TEXT("chess: ended on open"), bActive);
	PersonalUIChess::Close(TEXT("test"));
	TestTrue(TEXT("chess: back on close"), bActive);
	PersonalUIChess::SetSourceForTests(nullptr);
	// Held (not toggled): not back.
	bToggled = false;
	bActive = true;
	FPersonalNewInterface::FRetailSalvage Salvage;
	Salvage.Tool = 1;
	PersonalUISalvage::FSource SS;
	SS.Read = [&Salvage](FPersonalNewInterface::FRetailSalvage& Out) { Out = Salvage; return Salvage.Tool != 0; };
	SS.Act = [](FPersonalNewInterface::ESalvageAct, int32) { return true; };
	PersonalUISalvage::SetSourceForTests(&SS);
	PersonalUISalvage::Tick(0.f);
	TestFalse(TEXT("salvage: ended on open (held)"), bActive);
	Salvage.Tool = 0;
	PersonalUISalvage::Tick(0.f);
	TestFalse(TEXT("salvage: not back (it was held)"), bActive);
	PersonalUISalvage::SetSourceForTests(nullptr);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pictures

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServer2PicturesTest, "ACE.Personal.UI.Server2.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServer2PicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIServerWindows2Tests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FDeskFixture Fixture(TEXT("Server2Pictures"));
	// 2026-11-30 (gvbz, audit): the chess pieces are retail's pictures, read from the DAT (without the DAT files the squares are empty).
	UACEDatSubsystem* ArtDat = NewObject<UACEDatSubsystem>(NewObject<UGameInstance>());
	const bool bArt = ArtDat->LoadDatDirectory(ACETestDatDirectory()) && ArtDat->GetTextureResolver();
	if (bArt)
	{
		PersonalUIDatArt::SetResolverForTests(ArtDat->GetTextureResolver());
	}
	else
	{
		AddInfo(TEXT("The retail DAT files are not on this computer: the chess pieces are not drawn."));
	}
	ON_SCOPE_EXIT { PersonalUIDatArt::SetResolverForTests(nullptr); ArtDat->Deinitialize(); };
	const TSharedPtr<FJsonObject> Rects = LoadRects();
	if (!Rects)
	{
		AddInfo(TEXT("The references (-PersonalUITheme=, Reference/serverwindows2_rects.json) are not on this computer: pictures only."));
	}
	const FString OutDir = PictureDir() / TEXT("ServerWindows2");
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	TArray<FString> Summary;
	FVendorWorld VW;
	const PersonalUIVendor::FSource VS = VW.Source();
	FObjects Objects;
	for (int32 I = 0; I < 4; ++I)
	{
		Objects.Add(0x80000500 + I, TEXT("Thing"));
	}
	FPersonalNewInterface::FRetailSalvage Salvage;
	Salvage.Tool = 1;
	PersonalUISalvage::FSource SS;
	SS.Read = [&Salvage](FPersonalNewInterface::FRetailSalvage& Out) { Out = Salvage; return Salvage.Tool != 0; };
	SS.Act = [](FPersonalNewInterface::ESalvageAct, int32) { return true; };
	SS.Object = Objects.Fn();
	FPersonalNewInterface::FRetailTrade Trade;
	Trade.bOpen = true;
	Trade.PartnerName = TEXT("Test Name");
	PersonalUITrade::FSource TS;
	TS.Read = [&Trade](FPersonalNewInterface::FRetailTrade& Out) { Out = Trade; return Trade.bOpen; };
	TS.Act = [](FPersonalNewInterface::ETradeAct, int32) {};
	TS.Object = Objects.Fn();
	FPersonalNewInterface::FRetailChess Chess;
	PersonalUIChess::FSource CS;
	CS.Read = [&Chess](FPersonalNewInterface::FRetailChess& Out) { Out = Chess; return true; };
	PersonalUIVendor::SetSourceForTests(&VS);
	PersonalUISalvage::SetSourceForTests(&SS);
	PersonalUITrade::SetSourceForTests(&TS);
	PersonalUIChess::SetSourceForTests(&CS);
	ON_SCOPE_EXIT
	{
		PersonalUIVendor::SetSourceForTests(nullptr);
		PersonalUISalvage::SetSourceForTests(nullptr);
		PersonalUITrade::SetSourceForTests(nullptr);
		PersonalUIChess::SetSourceForTests(nullptr);
		PersonalUIVendor::Reset();
		PersonalUISalvage::Reset();
		PersonalUITrade::Reset();
		PersonalUIChess::Reset();
	};

	struct FShot
	{
		const TCHAR* Name;
		FString WindowId;
		TFunction<void()> Setup;
	};
	TArray<FShot> Shots;
	Shots.Add({TEXT("Vendor_Items"), PersonalUIVendor::WindowId, [&] { VW.V.Page = 0; VW.V.Selected = 0x7D000001; VW.V.Amount = 0; VW.V.AmountMax = 1; PersonalUIVendor::Reset(); PersonalUIVendor::Tick(0.f); }});
	Shots.Add({TEXT("Vendor_Buying"), PersonalUIVendor::WindowId, [&] { VW.V.Page = 1; VW.V.Buy = {{1, 0x7D000001}, {1, 0x7D000002}, {1, 0x7D000003}}; VW.V.Selected = 0x7D000002; PersonalUIVendor::Reset(); PersonalUIVendor::Tick(0.f); }});
	Shots.Add({TEXT("Vendor_Selling"), PersonalUIVendor::WindowId, [&] { VW.V.Page = 2; VW.V.Sell.Reset(); VW.V.SellSelected = 0; PersonalUIVendor::Reset(); PersonalUIVendor::Tick(0.f); }});
	Shots.Add({TEXT("Salvage_Empty"), PersonalUISalvage::WindowId, [&] { PersonalUIVendor::Reset(); Salvage.Queue.Reset(); PersonalUISalvage::Reset(); PersonalUISalvage::Tick(0.f); }});
	Shots.Add({TEXT("Salvage_Items"), PersonalUISalvage::WindowId, [&] { Salvage.Queue = {int32(0x80000500), int32(0x80000501), int32(0x80000502)}; PersonalUISalvage::Reset(); PersonalUISalvage::Tick(0.f); }});
	Shots.Add({TEXT("Trade_YouAccepted"), PersonalUITrade::WindowId, [&] { PersonalUISalvage::Reset(); Trade.Other = {int32(0x80000500), int32(0x80000501), int32(0x80000502), int32(0x80000503)}; Trade.Self = {int32(0x80000500), int32(0x80000501), int32(0x80000502)}; Trade.bSelfAccepted = true; Trade.bOtherAccepted = false; PersonalUITrade::Reset(); PersonalUITrade::Tick(0.f); }});
	Shots.Add({TEXT("Trade_OtherAccepted"), PersonalUITrade::WindowId, [&] { Trade.bSelfAccepted = false; Trade.bOtherAccepted = true; PersonalUITrade::Reset(); PersonalUITrade::Tick(0.f); }});
	Shots.Add({TEXT("Chess_NotInGame"), PersonalUIChess::WindowId, [&] { PersonalUITrade::Reset(); Chess = FPersonalNewInterface::FRetailChess(); PersonalUIChess::Reset(); PersonalUIChess::Open(TEXT("test")); }});
	Shots.Add({TEXT("Chess_NewGame"), PersonalUIChess::WindowId, [&]
	{
		Chess.bActive = Chess.bStarted = true;
		Chess.MyColor = 0;
		Chess.TurnColor = 0;
		Chess.Squares.Init(0, 64);
		static const int8 Back[8] = {4, 2, 3, 5, 6, 3, 2, 4};
		for (int32 X = 0; X < 8; ++X) { Chess.Squares[X] = Back[X]; Chess.Squares[8 + X] = 1; Chess.Squares[48 + X] = -1; Chess.Squares[56 + X] = -Back[X]; }
		PersonalUIChess::Reset();
		PersonalUIChess::Open(TEXT("test"));
	}});
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1200.f, Step), Css(800.f, Step));
		const int32 M = Css(48.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		for (const FShot& Shot : Shots)
		{
			PersonalUIVendor::Reset();
			PersonalUISalvage::Reset();
			PersonalUITrade::Reset();
			PersonalUIChess::Reset();
			PersonalUIWindows::CloseAll();
			D.Options = FPersonalUIDeskOptions();
			D.SetScreen(Screen, Step);
			PersonalUIWindows::Forget(Shot.WindowId);
			Shot.Setup();
			D.MoveTo(Shot.WindowId, FIntPoint(M, M));
			Render(Root, Screen);
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const FIntRect Win = D.Rect(Shot.WindowId);
			const FRef Ref = LoadRef(Rects, Step, Shot.Name);
			const FIntPoint CanvasSize = Ref.bValid ? FIntPoint(FMath::RoundToInt(Ref.CW), FMath::RoundToInt(Ref.CH)) : Win.Size() + FIntPoint(2 * M, 2 * M);
			const FIntRect Canvas(Win.Min - FIntPoint(M, M), Win.Min - FIntPoint(M, M) + CanvasSize);
			const FPicture Client = Crop(Picture, Canvas);
			const FString Base = OutDir / FString::Printf(TEXT("%d/%s"), Step, Shot.Name);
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
			// Chess: the names, To Move and the last move's outline are left out (gvbz): the lines above and under the board.
			TArray<FIntRect> Skip;
			if (FString(Shot.Name).StartsWith(TEXT("Chess_New")))
			{
				Skip.Add(FIntRect(Css(52.f, Step), Css(96.f, Step), Css(492.f, Step), Css(128.f, Step)));
				Skip.Add(FIntRect(Css(52.f, Step), Css(536.f, Step), Css(492.f, Step), Css(564.f, Step)));
			}
			FPicture Reference;
			if (LoadPng(ThemeDir() / FString::Printf(TEXT("Reference/%d/%s.png"), Step, Shot.Name), Reference))
			{
				SavePng(Base + TEXT("_pair.png"), Pair(Reference, Client));
				Summary.Add(FString::Printf(TEXT("%s | %d | mean difference %.1f"), Shot.Name, Step, MeanDifference(Reference, Client, Skip)));
			}
			const int32 Tol = Step == 100 ? 1 : 2;
			auto Check = [&](const FString& What, const FIntRect& Got, const FRefPart& P)
			{
				const FIntRect Local(Got.Min - Canvas.Min, Got.Max - Canvas.Min);
				const bool bOk = FMath::Abs(Local.Min.X - FMath::RoundToInt(P.X)) <= Tol && FMath::Abs(Local.Min.Y - FMath::RoundToInt(P.Y)) <= Tol
					&& FMath::Abs(Local.Width() - FMath::RoundToInt(P.W)) <= Tol && FMath::Abs(Local.Height() - FMath::RoundToInt(P.H)) <= Tol;
				const FString Line = FString::Printf(TEXT("%s: %s: %s at %d,%d %dx%d, reference %.1f,%.1f %.1fx%.1f"), *At, Shot.Name, *What, Local.Min.X, Local.Min.Y, Local.Width(), Local.Height(), P.X, P.Y, P.W, P.H);
				TestTrue(Line, bOk);
			};
			FRefPart WinPart;
			WinPart.X = Ref.WX; WinPart.Y = Ref.WY; WinPart.W = Ref.WW; WinPart.H = Ref.WH;
			Check(TEXT("window"), Win, WinPart);
			for (const FRefPart& Part : Ref.Find(TEXT("ac-panel__body")))
			{
				// The body under the window's head (the vendor's tab band is its head: the spec's BodyTopPx).
				FIntRect Body = D.BodyRect(Shot.WindowId);
				const FPersonalUIWindowSpec* Spec = D.FindSpec(Shot.WindowId);
				Body.Min.Y += Spec && Spec->BodyTopPx ? Spec->BodyTopPx(Step) : 0;
				Check(TEXT("body"), Body, Part);
			}
			const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Shot.WindowId);
			const TSharedPtr<SWidget> Content = Frame ? Frame->GetContent() : nullptr;
			TSharedPtr<SWidget> CloseButton;
			// Long check fixes (plan 46): the vendor's tabs and Close where the main menu window has them: the tabs 6 css px lower than the
			// reference (8 down, not 2), Close 7 down (not 5) with its right edge 9 css px from the inside's right (not 2).
			bool bTitleTabs = false;
			if (const TSharedPtr<SPersonalUIVendor> V = SPersonalUIVendor::FindIn(Content))
			{
				bTitleTabs = true;
				CloseButton = V->GetCloseButton();
				// Audit fixes 2 (gvbz, 2026-11-30): the tab row is the main menu window's (its line drawn along its foot, across the inside).
				// Fixes before the merge (2026-12-01): the inside is 21 whole slots wide (PersonalUIVendor::InsidePx; it was 900 css px).
				TestTrue(TEXT("vendor: the tab row with its line, across the window's inside"), V->GetTabRow().IsValid() && V->GetTab(0).IsValid()
					&& FMath::RoundToInt(V->GetTabRow()->GetDesiredSize().X * PersonalUIScale::Factor()) == PersonalUIVendor::InsidePx(PersonalUIScale::Step()).X);
				TestTrue(TEXT("vendor: the item row's bar is the chain bar"), V->GetRow() && V->GetRow()->GetBar() && V->GetRow()->GetBar()->IsChain());
				const TArray<FRefPart> Buttons = Ref.Find(TEXT("ac-btn"));
				for (const FRefPart& Part : Buttons)
				{
					Check(TEXT("button ") + Part.Text, RectOf(V->GetButton(Part.Text)), Part);
				}
				const TArray<FRefPart> Tabs = Ref.Find(TEXT("ac-tab"));
				for (int32 I = 0; I < Tabs.Num() && V->GetTab(I); ++I)
				{
					FRefPart Tab = Tabs[I];
					Tab.Y += Css(6.f, Step);
					Check(FString::Printf(TEXT("tab %d"), I + 1), RectOf(V->GetTab(I)), Tab);
				}
				for (const FRefPart& Part : Ref.Find(TEXT("ac-select")))
				{
					Check(TEXT("category"), RectOf(V->GetCategory()), Part);
				}
				const TArray<FRefPart> Slots = Ref.Starting(TEXT("ac-slot"));
				for (int32 I = 0; I < FMath::Min(2, Slots.Num()); ++I)
				{
					Check(FString::Printf(TEXT("slot %d"), I + 1), RectOf(V->GetRow()->GetSlot(I)), Slots[I]);
				}
			}
			else if (const TSharedPtr<SPersonalUISalvage> S = SPersonalUISalvage::FindIn(Content))
			{
				CloseButton = S->GetCloseButton();
				for (const FRefPart& Part : Ref.Find(TEXT("ac-btn")))
				{
					Check(TEXT("Salvage"), RectOf(S->GetSalvageButton()), Part);
				}
				const TArray<FRefPart> Slots = Ref.Starting(TEXT("ac-slot"));
				for (int32 I = 0; I < FMath::Min(2, Slots.Num()); ++I)
				{
					Check(FString::Printf(TEXT("slot %d"), I + 1), RectOf(S->GetRow()->GetSlot(I)), Slots[I]);
				}
			}
			else if (const TSharedPtr<SPersonalUITrade> T = SPersonalUITrade::FindIn(Content))
			{
				CloseButton = T->GetCloseButton();
				for (const FRefPart& Part : Ref.Find(TEXT("ac-btn")))
				{
					Check(TEXT("Clear All"), RectOf(T->GetClearAll()), Part);
				}
				const TArray<FRefPart> Slots = Ref.Starting(TEXT("ac-slot"));
				if (Slots.Num() >= 1)
				{
					Check(TEXT("their first slot"), RectOf(T->GetRow(false)->GetSlot(0)), Slots[0]);
				}
			}
			else if (const TSharedPtr<SPersonalUIChess> C = SPersonalUIChess::FindIn(Content))
			{
				const TArray<FRefPart> Buttons = Ref.Find(TEXT("ac-btn"));
				for (int32 I = 0; I < Buttons.Num(); ++I)
				{
					Check(TEXT("button ") + Buttons[I].Text, RectOf(C->GetButton(I)), Buttons[I]);
				}
			}
			if (Frame && Frame->GetWindow() && Frame->GetWindow()->GetCloseButton())
			{
				CloseButton = Frame->GetWindow()->GetCloseButton();
			}
			for (FRefPart Part : Ref.Find(TEXT("ac-winbtn")))
			{
				if (bTitleTabs)
				{
					Part.X -= Css(7.f, Step);
					Part.Y += Css(2.f, Step);
				}
				Check(TEXT("Close"), RectOf(CloseButton), Part);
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

// Before the merge (2026-12-01): the vendor's Items page while the amount changes (every step of the amount box's slider): nothing is
// built again. The window's pieces are the same objects and the price line's own texts show the new price.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPreMergeVendorAmountTest, "ACE.Personal.UI.PreMerge.VendorAmount",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPreMergeVendorAmountTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIServerWindows2Tests;
	using namespace PersonalUIVendor;
	FDeskFixture Fixture(TEXT("PreMergeVendorAmount"));
	PersonalUIScale::SetTestStep(100);
	FVendorWorld W;
	W.V.Page = 0;
	W.V.Selected = 0x7D000001;
	W.V.Amount = 1;
	W.V.AmountMax = 50;
	const FSource Src = W.Source();
	SetSourceForTests(&Src);
	ON_SCOPE_EXIT { SetSourceForTests(nullptr); PersonalUIVendor::Reset(); };
	PersonalUIVendor::Reset();
	PersonalUIVendor::Tick(0.f);
	const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(PersonalUIVendor::WindowId);
	const TSharedPtr<SPersonalUIVendor> V = Frame ? SPersonalUIVendor::FindIn(Frame->GetContent()) : nullptr;
	if (!TestTrue(TEXT("the vendor window"), V.IsValid()))
	{
		return false;
	}
	const int32 Built = V->GetBuildCount();
	const TSharedPtr<SPersonalUIServerRow> Row = V->GetRow();
	const TSharedPtr<SPersonalUISelect> Category = V->GetCategory();
	const TSharedPtr<SPersonalUIButton> Buy = V->GetButton(TEXT("Buy"));
	const TSharedPtr<SWidget> Cost = V->GetText(TEXT("cost")), Name = V->GetText(TEXT("name"));
	const TSharedPtr<SPersonalUITab> Tab = V->GetTab(0);
	TestTrue(TEXT("the window's pieces"), Row && Category && Buy && Cost && Name && Tab);
	TestEqual(TEXT("one: retail's price line"), V->GetCostShown(), FString(TEXT("costs 608p (you have 2,147,483,647p)")));
	// The slider dragged from 1 to 50 and back: a new amount at every tick.
	int32 Updates = V->GetCostUpdates();
	TArray<int32> Amounts;
	for (int32 A = 2; A <= 50; ++A) Amounts.Add(A);
	for (int32 A = 49; A >= 1; A -= 3) Amounts.Add(A);
	for (const int32 Amount : Amounts)
	{
		W.V.Amount = Amount;
		PersonalUIVendor::Tick(0.f);
		const FString At = FString::Printf(TEXT("amount %d: "), Amount);
		TestEqual(At + TEXT("the window was not built again"), V->GetBuildCount(), Built);
		TestEqual(At + TEXT("the price text was set once"), V->GetCostUpdates(), ++Updates);
		TestTrue(At + TEXT("the same row, drop-down, button, tab and texts"), V->GetRow() == Row && V->GetCategory() == Category && V->GetButton(TEXT("Buy")) == Buy
			&& V->GetTab(0) == Tab && V->GetText(TEXT("cost")) == Cost && V->GetText(TEXT("name")) == Name);
		TestEqual(At + TEXT("the price shown"), V->GetCostShown(), FString::Join(TextsFor(W.V, W.Objects.Fn()).CostParts, TEXT("")));
	}
	TestEqual(TEXT("back at one: retail's price line"), V->GetCostShown(), FString(TEXT("costs 608p (you have 2,147,483,647p)")));
	// The same amount again: nothing at all.
	PersonalUIVendor::Tick(0.f);
	TestEqual(TEXT("the same amount sets nothing"), V->GetCostUpdates(), Updates);
	TestEqual(TEXT("the same amount builds nothing"), V->GetBuildCount(), Built);
	// What is built in place is what a build shows for that amount.
	W.V.Amount = 3;
	PersonalUIVendor::Tick(0.f);
	const FString InPlace = V->GetCostShown();
	TestEqual(TEXT("three at 608"), InPlace, FString(TEXT("costs 1,824p (you have 2,147,483,647p)")));
	V->Refresh(true);
	TestEqual(TEXT("a forced build"), V->GetBuildCount(), Built + 1);
	TestEqual(TEXT("built for the amount: the same line"), V->GetCostShown(), InPlace);
	// Another selected item: fixes before the merge (2026-12-01), a selection builds nothing either; its name and price are set in place.
	W.V.Selected = 0x7D000003;
	W.V.Amount = 1;
	PersonalUIVendor::Tick(0.f);
	TestEqual(TEXT("another item: not built again"), V->GetBuildCount(), Built + 1);
	TestEqual(TEXT("another item: its name"), V->GetNameShown(), FString(TEXT("Parchment")));
	TestEqual(TEXT("another item: its price"), V->GetCostShown(), FString(TEXT("costs 5p (you have 2,147,483,647p)")));
	return true;
}
// After-merge build 4b (gvbz, 2026-12-02, standards 5.2): a dropped pack's protected items stay out of the vendor's and the salvage window's
// lists (the trade window's as before); items picked by hand and moved together are not filtered. Buy on the Buying tab with an Items-page
// item not in the list says so. The salvage row gets the chain bar when it holds more than it shows.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIServer2Build4bTest, "ACE.Personal.UI.Server2.Build4b",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIServer2Build4bTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIServerWindows2Tests;
	using namespace PersonalUIBackpack;
	FDeskFixture Fixture(TEXT("Server2Build4b"));
	FPersonalUIBackpackSnapshot S;
	S.bValid = true;
	S.PlayerGuid = 0x50000001;
	FPersonalUIBackpackPack Main;
	Main.Guid = 0x50000001;
	Main.bMain = true;
	Main.Slots = 102;
	FPersonalUIBackpackItem A;
	A.Guid = 0x80000101;
	Main.Items = {A};
	FPersonalUIBackpackPack Side;
	Side.Guid = 0x80000200;
	Side.Slots = 24;
	FPersonalUIBackpackItem C1, C2;
	C1.Guid = 0x80000201;
	C2.Guid = 0x80000202;
	Side.Items = {C1, C2};
	S.Packs = {Main, Side};
	auto Window = [](ERetailKind Kind)
	{
		FDropTarget T;
		T.Kind = EDropKind::Retail;
		T.RetailKind = Kind;
		T.bOwnWindow = true;
		return T;
	};
	const TPair<ERetailKind, EStepKind> Windows[] = {{ERetailKind::VendorSell, EStepKind::SellAdd}, {ERetailKind::Salvage, EStepKind::SalvageAdd}, {ERetailKind::Trade, EStepKind::TradeAdd}};
	FOpenPacks State;
	State.SetCharacter(FOpenPacks::Key(TEXT("Test Server"), TEXT("Test")));
	for (const TPair<ERetailKind, EStepKind>& Wd : Windows)
	{
		if (Wd.Key != ERetailKind::Trade)
		{
			const FPackDropPlan P = PlanPackDrop(S, State, Side.Guid, Window(Wd.Key), FItemFacts());
			TestTrue(TEXT("nothing protected: retail's own add of the pack, as before"), P.Plan.Steps.Num() == 1 && P.Plan.Steps[0].Item == Side.Guid);
		}
	}
	State.SetItemProtected(C1.Guid, true);
	for (const TPair<ERetailKind, EStepKind>& Wd : Windows)
	{
		const FPackDropPlan P = PlanPackDrop(S, State, Side.Guid, Window(Wd.Key), FItemFacts());
		TestTrue(FString::Printf(TEXT("window %d: the pack's other item only"), int32(Wd.Key)),
			P.Kind == EPackDrop::Contents && P.Plan.Steps.Num() == 1 && P.Plan.Steps[0].Item == C2.Guid && P.Plan.Steps[0].Kind == Wd.Value);
	}
	State.SetPackProtected(Side.Guid, true);
	for (const TPair<ERetailKind, EStepKind>& Wd : Windows)
	{
		TestEqual(FString::Printf(TEXT("window %d: a protected pack: nothing"), int32(Wd.Key)), PlanPackDrop(S, State, Side.Guid, Window(Wd.Key), FItemFacts()).Kind, EPackDrop::None);
	}
	TestEqual(TEXT("picked by hand, a protected one among them: both go in"), PlanDrop(S, {int32(C1.Guid), int32(C2.Guid)}, Window(ERetailKind::VendorSell), FItemFacts()).Steps.Num(), 2);

	// Buy with an Items-page item that is not in the buying list.
	{
		using namespace PersonalUIVendor;
		FVendorWorld W;
		const FSource Src = W.Source();
		SetSourceForTests(&Src);
		ON_SCOPE_EXIT { SetSourceForTests(nullptr); PersonalUIVendor::Reset(); };
		W.V.Page = 1;
		W.V.Buy = {{2, 0x7D000001}};
		W.V.Selected = 0x7D000002;
		TestEqual(TEXT("before: the list's line"), TextsFor(W.V, W.Objects.Fn()).LineOne[0], FString(TEXT("Buying ")));
		Press(TEXT("Buy"));
		TestEqual(TEXT("not in the list: nothing bought"), W.Acts.Num(), 0);
		TestEqual(TEXT("not in the list: the line says so"), TextsFor(W.V, W.Objects.Fn()).LineOne, TArray<FString>({NotInListLine}));
		W.V.Selected = 0x7D000001;
		TestEqual(TEXT("another selection: the list's line again"), NotInListShown(W.V), 0);
		Press(TEXT("Buy"));
		TestEqual(TEXT("a row of the list: bought as before"), W.Acts, TArray<FString>({ActText(EVendorAct::BuyRow)}));
		TestEqual(TEXT("the line gone"), TextsFor(W.V, W.Objects.Fn()).LineOne[0], FString(TEXT("Buying ")));
	}

	// The salvage row's chain bar: none while 18 fit, there with 19.
	{
		FPersonalNewInterface::FRetailSalvage Salvage;
		Salvage.Tool = 0x7E000001;
		FObjects Objects;
		for (int32 I = 0; I < 19; ++I)
		{
			Objects.Add(0x80000600 + I, TEXT("Thing"));
		}
		PersonalUISalvage::FSource SS;
		SS.Read = [&Salvage](FPersonalNewInterface::FRetailSalvage& Out) { Out = Salvage; return Salvage.Tool != 0; };
		SS.Act = [](FPersonalNewInterface::ESalvageAct, int32) { return true; };
		SS.Object = Objects.Fn();
		PersonalUISalvage::SetSourceForTests(&SS);
		ON_SCOPE_EXIT { PersonalUISalvage::SetSourceForTests(nullptr); PersonalUISalvage::Reset(); };
		for (const int32 Count : {18, 19})
		{
			Salvage.Queue.Reset();
			for (int32 I = 0; I < Count; ++I)
			{
				Salvage.Queue.Add(0x80000600 + I);
			}
			PersonalUISalvage::Reset();
			PersonalUIWindows::CloseAll();
			PersonalUISalvage::Tick(0.f);
			const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(PersonalUISalvage::WindowId);
			const TSharedPtr<SPersonalUISalvage> W = Frame ? SPersonalUISalvage::FindIn(Frame->GetContent()) : nullptr;
			if (TestTrue(TEXT("the salvage window"), W.IsValid() && W->GetRow().IsValid()))
			{
				TestEqual(FString::Printf(TEXT("%d items: the chain bar %s"), Count, Count > 18 ? TEXT("there") : TEXT("not there")), W->GetRow()->GetBar().IsValid(), Count > 18);
			}
		}
	}
	return true;
}

#endif
