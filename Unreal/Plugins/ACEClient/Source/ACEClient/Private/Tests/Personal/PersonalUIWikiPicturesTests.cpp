#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIWikiStandIn.h"
#include "Brushes/SlateColorBrush.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalUIChatWidgets.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIGemHeading.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMapPage.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"

/**
 * New interface, the wiki window (2026-12-05): the pictures, at every step. The Config rows with the option on and off; the Map
 * page's Dereth line without the gem, with it, lit and under the pointer, enlarged 3 times; the window's frame and title line (four
 * gems, Minimize, Close) with a still stand-in for the page (the page area's own ground: no browser is made); and the minimized
 * window (the small frame in the same crop as the title line).
 */
namespace PersonalUIWikiPictures
{
	using namespace PersonalUIChatTests;
	namespace Wiki = PersonalUIWiki;
	using PersonalUIWikiTests::FMapScope;
	using PersonalUIWikiTests::FOptionScope;
	using PersonalUIWikiTests::FStandInScope;

	const FSlateColorBrush& Ground()
	{
		static const FSlateColorBrush Brush(FLinearColor(FColor(0x30, 0x30, 0x34)));
		return Brush;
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
				Out.Pixels[Y * Out.W + X] = P.Pixels[(Y / Times) * P.W + X / Times];
			}
		}
		return Out;
	}

	FPicture Stack(const TArray<FPicture>& Parts)
	{
		FPicture Out;
		for (const FPicture& P : Parts)
		{
			Out.W = FMath::Max(Out.W, P.W);
			Out.H += P.H;
		}
		Out.Pixels.Init(FColor(0x30, 0x30, 0x34), Out.W * Out.H);
		int32 Top = 0;
		for (const FPicture& P : Parts)
		{
			for (int32 Y = 0; Y < P.H; ++Y)
			{
				FMemory::Memcpy(&Out.Pixels[(Top + Y) * Out.W], &P.Pixels[Y * P.W], P.W * sizeof(FColor));
			}
			Top += P.H;
		}
		return Out;
	}

	bool Near(const FColor& A, const FColor& B, int32 Within)
	{
		return FMath::Abs(int32(A.R) - B.R) <= Within && FMath::Abs(int32(A.G) - B.G) <= Within && FMath::Abs(int32(A.B) - B.B) <= Within;
	}

	float MeanLuma(const FPicture& P)
	{
		double Sum = 0.0;
		for (const FColor& C : P.Pixels)
		{
			Sum += 0.299 * C.R + 0.587 * C.G + 0.114 * C.B;
		}
		return P.Pixels.Num() ? float(Sum / P.Pixels.Num()) : 0.f;
	}

	/** A piece alone on the test ground, with room around it: the picture, and the piece's place in it. */
	FPicture RenderPiece(const TSharedRef<SWidget>& Piece, FIntPoint SizePx, int32 Room)
	{
		const FIntPoint Screen = SizePx + FIntPoint(2 * Room, 2 * Room);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
			[
				SNew(SPersonalUIScaler)
				[
					SNew(SBox).Padding(PersonalUIScale::Units(Room))
					[
						SNew(SBox).WidthOverride(PersonalUIScale::Units(SizePx.X)).HeightOverride(PersonalUIScale::Units(SizePx.Y))[Piece]
					]
				]
			];
		Render(Root, Screen);
		return Render(Root, Screen);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiPicturesTest, "ACE.Personal.UI.Wiki.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiPictures;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FOptionScope Scope;
	FMapScope Map(TEXT("WikiPictures"));
	FStandInScope StandIn;
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(true);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	ON_SCOPE_EXIT
	{
		Wiki::CloseWindow(TEXT("test"));
		FPersonalNewInterface::SetActive(bWasActive);
	};
	const FString Out = PictureDir() / TEXT("Wiki");
	TArray<FString> Made;
	const auto Save = [&](int32 Step, const TCHAR* Name, const FPicture& Picture)
	{
		SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Picture);
		Made.Add(FString::Printf(TEXT("%d/%s"), Step, Name));
	};
	Wiki::SetAddressText(TEXT("http://10.0.0.2:8080/wiki/Home"), TEXT("test"));

	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);

		// --- The Config rows with the label Self Hosted Wiki Page, on and off -----------------------------------------------------------------
		{
			float Luma[2] = {0.f, 0.f};
			for (const bool bOn : {false, true})
			{
				Wiki::SetOn(bOn, TEXT("test"));
				const TSharedRef<SPersonalUISettingsPage> Config = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::GamePlay);
				const TSharedPtr<SPersonalUICheck> Check = Config->GetCheck(Wiki::OptionLabel);
				const TSharedPtr<SPersonalUITextInput> Field = Config->GetField(SPersonalUISettingsPage::WikiAddressField);
				const FIntRect* CheckAt = Config->GetPlaced().Find(*(FString(TEXT("content:check ")) + Wiki::OptionLabel));
				if (!TestTrue(At + TEXT(": the Game Play page's two rows"), Check.IsValid() && Field.IsValid() && CheckAt && Config->GetScrollBox().IsValid()))
				{
					return false;
				}
				const FIntPoint Size(Css(900.f, Step), Css(760.f, Step));
				// The rows scrolled into the box, then the page drawn.
				Config->GetScrollBox()->SetOffsetPx(float(FMath::Max(0, Css(float(CheckAt->Min.Y), Step) - Css(200.f, Step))));
				RenderPiece(Config, Size, Css(20.f, Step));
				Config->GetScrollBox()->SetOffsetPx(float(FMath::Max(0, Css(float(CheckAt->Min.Y), Step) - Css(200.f, Step))));
				const FPicture Page = RenderPiece(Config, Size, Css(20.f, Step));
				const FIntRect CheckRect = RectOf(Check), FieldRect = RectOf(Field);
				TestTrue(At + TEXT(": the check box and the address box are drawn, the box under the check box"), CheckRect.Area() > 0 && FieldRect.Area() > 0
					&& FMath::Abs(FieldRect.Min.Y - CheckRect.Min.Y - Css(32.f, Step)) <= 1 && FieldRect.Min.X == CheckRect.Min.X && FMath::Abs(FieldRect.Height() - Css(32.f, Step)) <= 1);
				const FIntRect Rows(FIntPoint(FieldRect.Min.X - Css(12.f, Step), CheckRect.Min.Y - Css(10.f, Step)), FIntPoint(FieldRect.Max.X + Css(12.f, Step), FieldRect.Max.Y + Css(10.f, Step)));
				Save(Step, bOn ? TEXT("Config_Wiki_On") : TEXT("Config_Wiki_Off"), Crop(Page, Rows));
				Luma[bOn ? 1 : 0] = MeanLuma(Crop(Page, FieldRect));
			}
			TestTrue(FString::Printf(TEXT("%s, off: the address box is drawn not available (dimmer: %.1f against %.1f)"), *At, Luma[0], Luma[1]), Luma[0] < Luma[1] - 1.f);
		}
		const FIntPoint Screen(Css(1200.f, Step), Css(900.f, Step));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		D.Options.bUiLocked = false;
		D.Options.bSnap = false;

		// --- The Dereth line: without the gem, with it, lit, under the pointer; enlarged 3 times ----------------------------------------
		{
			Wiki::CloseWindow(TEXT("test"));
			Wiki::SetOn(false, TEXT("test"));
			const TSharedRef<SPersonalUIMapPage> Page = SNew(SPersonalUIMapPage).WindowId(TEXT("Test"));
			const TSharedRef<SPersonalUIGemHeading> Line = Page->GetMapHeading().ToSharedRef();
			const TSharedPtr<SPersonalUIGem> Gem = Line->GetExtraGems()[0];
			const FIntPoint Size(Page->MapRectPx().Width(), PersonalUIFonts::LineHeightPx(PersonalUIFonts::Section(), Step));
			const int32 Room = Css(10.f, Step);
			TArray<FPicture> Rows;
			Rows.Add(RenderPiece(Line, Size, Room));
			const int32 GemPx = PersonalUISizes::Px(PersonalUISizes::ESize::GemSmall, Step);
			const TArray<int32> OffLefts = Line->GemLeftsPx(Size.X);
			Wiki::SetOn(true, TEXT("test"));
			Rows.Add(RenderPiece(Line, Size, Room));
			const TArray<int32> OnLefts = Line->GemLeftsPx(Size.X);
			// The gem's place in the picture: where the Compass gem was; its face's middle is the gem's dark ground, not the plain gold face.
			const int32 WikiLeft = Line->ExtraGemLeftsPx(Size.X)[0];
			const FIntPoint Middle(Room + WikiLeft + GemPx / 2, Room + Size.Y / 2);
			TestTrue(At + TEXT(": the wiki gem is drawn where the Compass gem was, and the Compass gem one pitch to the left"), WikiLeft == OffLefts[0]
				&& OnLefts[0] == OffLefts[0] - GemPx - Css(10.f, Step));
			{
				// Off the gem's place shows the Compass gem; on it shows the wiki gem: the two rows differ there, and nowhere right of it.
				int32 Differ = 0, DifferRight = 0;
				for (int32 Y = 0; Y < Rows[0].H; ++Y)
				{
					for (int32 X = 0; X < Rows[0].W; ++X)
					{
						if (!Near(Rows[0].Pixels[Y * Rows[0].W + X], Rows[1].Pixels[Y * Rows[1].W + X], 2))
						{
							++Differ;
							DifferRight += X > Room + OffLefts[0] + GemPx + Css(4.f, Step) ? 1 : 0;
						}
					}
				}
				TestTrue(FString::Printf(TEXT("%s: with the option on only the line left of zoom in changes (%d pixels differ, %d right of the gem)"), *At, Differ, DifferRight), Differ > 100 && DifferRight == 0);
			}
			Wiki::OpenWindow(TEXT("test"));
			Rows.Add(RenderPiece(Line, Size, Room));
			TestTrue(At + TEXT(": the window open: the gem is lit (its green face)"), Gem->IsOn() && Rows[2].At(Middle.X, Middle.Y).G > Rows[2].At(Middle.X, Middle.Y).R + 20);
			// Minimized, the gem stays lit; a click on it brings the window back.
			Wiki::SetMinimized(true, TEXT("test"));
			TestTrue(At + TEXT(": the window minimized: the gem stays lit"), Wiki::IsMinimized() && !Wiki::IsWindowOpen() && Gem->IsOn());
			Gem->Click();
			TestTrue(At + TEXT(": a click on the lit gem brings the minimized window back"), Wiki::IsWindowOpen() && !Wiki::IsMinimized() && Gem->IsOn());
			Wiki::CloseWindow(TEXT("test"));
			TestTrue(At + TEXT(": closed, the gem is not lit"), !Gem->IsOn());
			Gem->OnMouseEnter(FGeometry(), FPointerEvent());
			Rows.Add(RenderPiece(Line, Size, Room));
			TestTrue(At + TEXT(": under the pointer the gem shows its hover look"), Gem->GetLook() == EPersonalUIPressLook::Hover && Gem->GetSymbolName() == FName(TEXT("sym_wiki_sm_off_hover"))
				&& Gem->GetBodyName() == FName(TEXT("gem_sm_off_hover")));
			Gem->OnMouseLeave(FPointerEvent());
			for (FPicture& Row : Rows)
			{
				Row = Enlarge(Row, 3);
			}
			Save(Step, TEXT("Map_Dereth_Wiki_x3"), Stack(Rows));
		}

		// --- The window: the frame, the title line, the page's box with a still stand-in for the page -------------------------------------
		{
			Wiki::SetOn(true, TEXT("test"));
			PersonalUIWindows::Forget(Wiki::WindowId);
			Wiki::OpenWindow(TEXT("test"));
			D.Options.bUiLocked = false;
			D.MoveTo(Wiki::WindowId, FIntPoint(Css(60.f, Step), Css(60.f, Step)));
			const TSharedRef<SWidget> Root = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			const FIntRect Window = D.Rect(Wiki::WindowId);
			const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Wiki::WindowId);
			const TSharedPtr<SPersonalUIWikiWindow> Content = Frame ? StaticCastSharedPtr<SPersonalUIWikiWindow>(Frame->GetContent()) : nullptr;
			if (!TestTrue(At + TEXT(": the window is drawn"), Content.IsValid() && Window.Width() == Css(1016.f, Step) + 2 * PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step)))
			{
				continue;
			}
			Save(Step, TEXT("Wiki_Window"), Crop(Picture, Window));
			const FIntRect Heading = RectOf(Content->GetHeading());
			const FIntPoint Grow(Css(6.f, Step), Css(12.f, Step));
			const FIntRect TitleCrop(Heading.Min - Grow, FIntPoint(Window.Max.X, Heading.Max.Y + Grow.Y));
			Save(Step, TEXT("Wiki_TitleLine_x3"), Enlarge(Crop(Picture, TitleCrop), 3));
			const FIntRect MinimizeAt = RectOf(Content->GetMinimizeButton()), CloseAt = RectOf(Content->GetCloseButton());
			TestTrue(At + TEXT(": Minimize is drawn left of Close, 4 css px between, the same size"), MinimizeAt.Size() == CloseAt.Size() && MinimizeAt.Min.Y == CloseAt.Min.Y
				&& CloseAt.Min.X - MinimizeAt.Max.X == Css(4.f, Step) && MinimizeAt.Width() == PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step));
			TestTrue(At + TEXT(": the title line with its tail ends before Minimize"), Heading.Max.X < MinimizeAt.Min.X && RectOf(Content->GetGem(3)).Max.X + Css(100.f, Step) == Heading.Max.X);
			// The pieces where the layout puts them, and the page area the interface's dark ground with the thin line around it.
			const FIntRect Body = D.BodyRect(Wiki::WindowId);
			const SPersonalUIWikiWindow::FLayout L = SPersonalUIWikiWindow::LayoutFor(Body.Size(), Step);
			const FIntRect PageAt = RectOf(Content->GetPage());
			TestTrue(At + TEXT(": the page is where the layout puts it"), PageAt == FIntRect(Body.Min + L.Page.Min, Body.Min + L.Page.Max));
			TestTrue(At + TEXT(": the page area is the dark ground, never white"), Near(Picture.At(PageAt.Min.X + PageAt.Width() / 2, PageAt.Min.Y + PageAt.Height() / 2), Wiki::PageGround(), 3)
				&& Near(Picture.At(PageAt.Min.X + 1, PageAt.Min.Y + 1), Wiki::PageGround(), 3));
			// (The offscreen picture draws the line a little darker than its sRGB value: 127,106,74 for 144,120,84; within 24.)
			const FColor ThinLine = PersonalUIPaint::ThinLine().ToFColor(true);
			TestTrue(At + TEXT(": the thin line around the page"), Near(Picture.At(Body.Min.X + L.Box.Min.X, Body.Min.Y + L.Box.Min.Y + L.Box.Height() / 2), ThinLine, 24)
				&& Near(Picture.At(Body.Min.X + L.Box.Min.X + L.Box.Width() / 2, Body.Min.Y + L.Box.Max.Y - 1), ThinLine, 24));
			// The gems on the title line: four, the last one 100 css px before the line's end; each sign centered on its gem.
			const int32 GemPx = PersonalUISizes::Px(PersonalUISizes::ESize::GemSmall, Step);
			for (int32 I = 0; I < 4; ++I)
			{
				const FIntRect Gem = RectOf(Content->GetGem(I));
				TestTrue(FString::Printf(TEXT("%s: gem %d is %d px, on the title line's middle"), *At, I, Gem.Width()), Gem.Width() == GemPx && Gem.Height() == GemPx
					&& FMath::Abs((Gem.Min.Y + Gem.Max.Y) - (Heading.Min.Y + Heading.Max.Y)) <= 1);
			}
			for (const int32 Index : {2, 3})
			{
				// Reload and Home (always available): the sign's dark pixels on the gold face, their box against the gem's box.
				const TCHAR* Name = Index == 2 ? TEXT("Reload") : TEXT("Home");
				const FIntRect Gem = RectOf(Content->GetGem(Index));
				const FColor Face = Picture.At(Gem.Min.X + GemPx / 2, Gem.Min.Y + GemPx / 4);
				int32 MinX = MAX_int32, MaxX = MIN_int32, MinY = MAX_int32, MaxY = MIN_int32;
				const int32 Reach = FMath::RoundToInt32(GemPx * 0.30f);
				for (int32 Y = Gem.Min.Y + GemPx / 2 - Reach; Y <= Gem.Min.Y + GemPx / 2 + Reach; ++Y)
				{
					for (int32 X = Gem.Min.X + GemPx / 2 - Reach; X <= Gem.Min.X + GemPx / 2 + Reach; ++X)
					{
						const FColor C = Picture.At(X, Y);
						if (int32(C.R) + C.G + C.B < (int32(Face.R) + Face.G + Face.B) * 62 / 100)
						{
							MinX = FMath::Min(MinX, X);
							MaxX = FMath::Max(MaxX, X);
							MinY = FMath::Min(MinY, Y);
							MaxY = FMath::Max(MaxY, Y);
						}
					}
				}
				const float OffX = (MinX + MaxX + 1) / 2.f - (Gem.Min.X + Gem.Max.X) / 2.f, OffY = (MinY + MaxY + 1) / 2.f - (Gem.Min.Y + Gem.Max.Y) / 2.f;
				AddInfo(FString::Printf(TEXT("%s: the %s sign's drawn box is %.1f, %.1f px off its gem's middle"), *At, Name, OffX, OffY));
				TestTrue(FString::Printf(TEXT("%s: the %s sign is centered on its gem (%.1f, %.1f px off)"), *At, Name, OffX, OffY), MinX <= MaxX && FMath::Abs(OffX) <= 1.5f && FMath::Abs(OffY) <= 1.5f);
			}
			// --- The minimized window: the small frame alone, its button on the place of Minimize; the same crop as the title line ---------
			{
				const FColor WindowMiddle = Picture.At((Window.Min.X + Window.Max.X) / 2, (Window.Min.Y + Window.Max.Y) / 2);
				Content->GetMinimizeButton()->Click();
				Render(Root, Screen);
				const FPicture Small = Render(Root, Screen);
				const TSharedPtr<SPersonalUIFrameWindow> SmallFrame = PersonalUIWindows::Find(Wiki::MinimizedId);
				const TSharedPtr<SPersonalUIChatMinimized> SmallContent = SmallFrame ? StaticCastSharedPtr<SPersonalUIChatMinimized>(SmallFrame->GetContent()) : nullptr;
				if (TestTrue(At + TEXT(": minimized: the small frame is drawn"), Wiki::IsMinimized() && SmallContent.IsValid() && SmallContent->GetButton().IsValid()))
				{
					Save(Step, TEXT("Wiki_Minimized_x3"), Enlarge(Crop(Small, TitleCrop), 3));
					TestTrue(At + TEXT(": the small frame's button is drawn on the place of Minimize"), RectOf(SmallContent->GetButton()) == MinimizeAt);
					const FIntRect SmallAt = D.Rect(Wiki::MinimizedId);
					TestTrue(FString::Printf(TEXT("%s: the small frame is the chat's (%d px a side), by the window's top right corner"), *At, SmallAt.Width()), SmallAt.Size() == FIntPoint(PersonalUIChat::MinimizedSidePx(Step), PersonalUIChat::MinimizedSidePx(Step))
						&& Window.Max.X - SmallAt.Max.X < Css(48.f, Step) && SmallAt.Min.Y - Window.Min.Y < Css(16.f, Step) && SmallAt.Min.Y >= Window.Min.Y);
					// The window itself is gone: its middle and its head show the ground behind.
					const FColor Behind = Small.At((Window.Min.X + Window.Max.X) / 2, (Window.Min.Y + Window.Max.Y) / 2);
					TestTrue(At + TEXT(": the window is not drawn while minimized"), Near(Behind, FColor(0x30, 0x30, 0x34), 6) && !Near(Behind, WindowMiddle, 6)
						&& Near(Small.At(Window.Min.X + Css(40.f, Step), Window.Min.Y + Css(20.f, Step)), FColor(0x30, 0x30, 0x34), 6));
					SmallContent->GetButton()->Click();
					TestTrue(At + TEXT(": the small frame's button brings the window back where it was"), Wiki::IsWindowOpen() && !Wiki::IsMinimized() && D.Rect(Wiki::WindowId) == Window);
				}
			}
			Wiki::CloseWindow(TEXT("test"));
			PersonalUIWindows::Forget(Wiki::WindowId);
		}
	}
	AddInfo(FString::Printf(TEXT("Pictures in %s: %s"), *Out, *FString::Join(Made, TEXT(", "))));
	return true;
}
#endif
