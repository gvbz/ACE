// New interface, server windows run 2 (2026-11-30): the chess window (PersonalUIChess.h).
#include "Personal/UI/PersonalUIChess.h"
#include "Personal/UI/PersonalUIDatArt.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "UI/ACEUIResourceResolver.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIChessData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	// The references' colors.
	FLinearColor Light(bool bInGame) { return bInGame ? FLinearColor(FColor(208, 196, 168)) : FLinearColor(FColor(136, 128, 110)); }
	FLinearColor Dark(bool bInGame) { return bInGame ? FLinearColor(FColor(129, 109, 79)) : FLinearColor(FColor(84, 71, 52)); }
	FLinearColor FrameLine() { return FLinearColor(FColor(118, 70, 21)); }
	FLinearColor FrameFill() { return FLinearColor(FColor(31, 23, 13)); }
	FLinearColor LabelColor() { return FLinearColor(FColor(224, 199, 126)); }
	FLinearColor WhitePiece() { return FLinearColor(FColor(246, 241, 228)); }
	FLinearColor BlackPiece() { return FLinearColor(FColor(22, 18, 13)); }

	/** A white rounded brush of a radius (kept for the frame's drawing; the color is the tint). */
	const FSlateBrush* RoundBrush(float Radius)
	{
		static TMap<int32, TSharedPtr<FSlateRoundedBoxBrush>> Brushes;
		const int32 Key = FMath::Max(1, FMath::RoundToInt(Radius * 4.f));
		TSharedPtr<FSlateRoundedBoxBrush>& B = Brushes.FindOrAdd(Key);
		if (!B)
		{
			B = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::White, Key / 4.f);
		}
		return B.Get();
	}

	/** One white brush for every flat fill (a brush must outlive the frame's drawing; the color is the tint). */
	const FSlateBrush* White()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	/** Retail's selection frame (the DAT's 0x06004D09, as RefreshMiniGameOverlays draws it), or null outside the game. */
	const FSlateBrush* SelectionFrame()
	{
		static FSlateBrush Brush;
		static TStrongObjectPtr<UTexture2D> Texture;
		if (!Texture.IsValid())
		{
			UACEClientSubsystem* C = PersonalUIServerWindows::Client();
			UACEUIResourceResolver* R = C ? C->GetUIResourceResolver() : nullptr;
			UTexture2D* T = R ? R->ResolveIconTexture(0x06004D09) : nullptr;
			if (!T)
			{
				return nullptr;
			}
			Texture.Reset(T);
			Brush.SetResourceObject(T);
			Brush.DrawAs = ESlateBrushDrawType::Image;
			Brush.ImageSize = FVector2D(32.0, 32.0);
		}
		return &Brush;
	}

	/** The board's frame: a thin line around a dark fill. */
	class SPersonalUIChessFrame : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUIChessFrame)
			{
				_Visibility = EVisibility::HitTestInvisible;
			}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), float(Size.Y)), White(), ESlateDrawEffect::None, FrameFill());
			for (const FVector4f R : {FVector4f(0.f, 0.f, float(Size.X), 2.f), FVector4f(0.f, float(Size.Y - 2), float(Size.X), 2.f), FVector4f(0.f, 0.f, 2.f, float(Size.Y)), FVector4f(float(Size.X - 2), 0.f, 2.f, float(Size.Y))})
			{
				FSlateDrawElement::MakeBox(Out, Layer + 1, PersonalUIPaint::Px(G, R.X, R.Y, R.Z, R.W), White(), ESlateDrawEffect::None, FrameLine());
			}
			return Layer + 2;
		}
	};

	/** A square: its color, its piece (retail's picture), the selection frame; a click acts. */
	class SPersonalUIChessSquare : public SPersonalUIPressable
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUIChessSquare) : _bLight(false), _bInGame(true), _Piece(0) {}
			SLATE_ARGUMENT(bool, bLight)
			SLATE_ARGUMENT(bool, bInGame)
			SLATE_ARGUMENT(int8, Piece)
			SLATE_ATTRIBUTE(bool, bSelected)
			SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs)
		{
			bLight = InArgs._bLight;
			bInGame = InArgs._bInGame;
			Piece = InArgs._Piece;
			bSelected = InArgs._bSelected;
			OnAct = InArgs._OnClicked;
		}
		int8 GetChessPiece() const { return Piece; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), float(Size.Y)), White(), ESlateDrawEffect::None, bLight ? Light(bInGame) : Dark(bInGame));
			// 2026-11-30 (gvbz, audit): retail's piece pictures from the game's art, over the whole square, not font characters.
			if (const FSlateBrush* Picture = PersonalUIDatArt::Brush(PersonalUIChess::PiecePicture(Piece)))
			{
				FSlateDrawElement::MakeBox(Out, Layer + 1, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), float(Size.Y)), Picture);
			}
			if (bSelected.Get(false))
			{
				if (const FSlateBrush* Frame = SelectionFrame())
				{
					FSlateDrawElement::MakeBox(Out, Layer + 3, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), float(Size.Y)), Frame);
				}
				else
				{
					for (const FVector4f R : {FVector4f(0.f, 0.f, float(Size.X), 2.f), FVector4f(0.f, float(Size.Y - 2), float(Size.X), 2.f), FVector4f(0.f, 0.f, 2.f, float(Size.Y)), FVector4f(float(Size.X - 2), 0.f, 2.f, float(Size.Y))})
					{
						FSlateDrawElement::MakeBox(Out, Layer + 3, PersonalUIPaint::Px(G, R.X, R.Y, R.Z, R.W), White(), ESlateDrawEffect::None, FLinearColor(FColor(0xD9, 0xA8, 0x3A)));
					}
				}
			}
			return Layer + 4;
		}
	private:
		bool bLight = false;
		bool bInGame = true;
		int8 Piece = 0;
		TAttribute<bool> bSelected;
	};
}

namespace PersonalUIChess
{
using namespace PersonalUIChessData;
using FRetailChess = FPersonalNewInterface::FRetailChess;
using EChessAct = FPersonalNewInterface::EChessAct;

namespace
{
	struct FState
	{
		TOptional<FSource> TestSource;
		bool bOpen = false;
		bool bInGameShown = false;
		bool bClosingOwn = false;
		int32 PageId = INDEX_NONE;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: chess %s"), *Text);
	}

	const FSource& Src()
	{
		static FSource Game;
		if (S().TestSource.IsSet())
		{
			return S().TestSource.GetValue();
		}
		if (!Game.Read)
		{
			Game.Read = [](FRetailChess& Out) { return FPersonalNewInterface::ReadRetailChess(PersonalUIServerWindows::Binder(), Out); };
			Game.Act = [](EChessAct Act, int32 A, int32 B) { FPersonalNewInterface::RetailChessAct(PersonalUIServerWindows::Binder(), Act, A, B); };
		}
		return Game;
	}

	FRetailChess ReadNow()
	{
		FRetailChess V;
		if (Src().Read)
		{
			Src().Read(V);
		}
		return V;
	}

	TSharedPtr<SPersonalUIChess> Content()
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(WindowId);
		return Frame ? SPersonalUIChess::FindIn(Frame->GetContent()) : nullptr;
	}

	void OpenWindow()
	{
		if (!PersonalUIWindows::HasLayer() && !S().TestSource.IsSet())
		{
			return;
		}
		const bool bInGame = ReadNow().bActive;
		S().bInGameShown = bInGame;
		PersonalUIWindows::Open(MakeSpec(bInGame), SNew(SPersonalUIChess));
	}
}

void SetSourceForTests(const FSource* Source)
{
	S().TestSource = Source ? TOptional<FSource>(*Source) : TOptional<FSource>();
}

FIntPoint SquareAt(int32 Column, int32 RowFromTop, int32 MyColor)
{
	// Retail (TryHandleChessBoardClick, RefreshMiniGameOverlays): the own color at the bottom; black's view mirrored.
	return MyColor == 1 ? FIntPoint(7 - Column, RowFromTop) : FIntPoint(Column, 7 - RowFromTop);
}

FString FileLabel(int32 Column, int32 MyColor)
{
	const FIntPoint Sq = SquareAt(Column, 0, MyColor);
	return FString::Chr(TCHAR('A' + Sq.X));
}

FString RankLabel(int32 RowFromTop, int32 MyColor)
{
	const FIntPoint Sq = SquareAt(0, RowFromTop, MyColor);
	return FString::FromInt(Sq.Y + 1);
}

uint32 PiecePicture(int8 Piece)
{
	// Retail (GameBoardGrid::GetPieceDID, UI_MiniGame_PieceIconArray; UACEUIGameplayBinder::RefreshMiniGameOverlays): white's six from
	// 0x06004CFD in the DAT's order pawn, bishop, knight, rook, queen, king; black's six after them.
	static const uint32 Offsets[] = {0, 0, 2, 1, 3, 4, 5};
	const int32 Kind = FMath::Abs(int32(Piece));
	return Kind >= 1 && Kind <= 6 ? 0x06004CFDu + Offsets[Kind] + (Piece < 0 ? 6u : 0u) : 0u;
}

FString PieceGlyph(int8 Piece)
{
	// White's outlined glyphs (U+2654 king to U+2659 pawn) and black's filled ones (U+265A to U+265F); codes 1 P, 2 N, 3 B, 4 R, 5 Q, 6 K.
	static const int32 Offset[7] = {0, 5, 4, 3, 2, 1, 0};
	const int32 Kind = FMath::Clamp<int32>(FMath::Abs(Piece), 0, 6);
	if (Kind == 0)
	{
		return FString();
	}
	return FString::Chr(TCHAR((Piece > 0 ? 0x2654 : 0x265A) + Offset[Kind]));
}

void SquareClicked(int32 Column, int32 RowFromTop)
{
	const FRetailChess V = ReadNow();
	if (!V.bActive)
	{
		return;
	}
	const FIntPoint Sq = SquareAt(Column, RowFromTop, V.MyColor);
	if (Src().Act)
	{
		Src().Act(EChessAct::Square, Sq.X, Sq.Y);
	}
}

void PressResign()
{
	Log(TEXT("Resign"));
	if (Src().Act)
	{
		Src().Act(EChessAct::Resign, 0, 0);
	}
}

void PressStalemate()
{
	Log(ReadNow().bStalemateOffered ? TEXT("Retract") : TEXT("Stalemate"));
	if (Src().Act)
	{
		Src().Act(EChessAct::Stalemate, 0, 0);
	}
}

bool IsOpen()
{
	return S().bOpen;
}

void Open(const TCHAR* Source)
{
	FState& St = S();
	if (!St.bOpen)
	{
		St.bOpen = true;
		PersonalUIServerWindows::OnCursorWindowOpened(WindowId);
		Log(FString::Printf(TEXT("opened (%s)"), Source));
	}
	OpenWindow();
}

void Close(const TCHAR* Source)
{
	FState& St = S();
	if (!St.bOpen)
	{
		return;
	}
	St.bOpen = false;
	if (PersonalUIWindows::IsOpen(WindowId))
	{
		St.bClosingOwn = true;
		PersonalUIWindows::Close(WindowId, Source);
		St.bClosingOwn = false;
	}
	PersonalUIServerWindows::OnCursorWindowClosed(WindowId);
	// As retail's close of its page: the window goes, the game goes on.
	Log(FString::Printf(TEXT("closed (%s)"), Source));
}

FPersonalUIWindowSpec MakeSpec(bool bInGame)
{
	FPersonalUIWindowSpec Spec;
	Spec.Id = WindowId;
	Spec.Title = TEXT("Chess");
	Spec.bClose = true;
	Spec.bPin = false;
	Spec.bSnaps = true;
	Spec.Resize = EPersonalUIResize::None;
	// Chess_NewGame 440 by 526; Chess_NotInGame 440 by 442.
	Spec.DefaultInsideCss = FVector2D(440.0, bInGame ? 526.0 : 442.0);
	Spec.DefaultPlace = FVector2D(0.8, 0.4);
	Spec.OnClosed = [](const FString& Source)
	{
		if (!S().bClosingOwn)
		{
			Close(*Source);
		}
	};
	return Spec;
}

void Register()
{
	Unregister();
	FPersonalNewInterface::FPageTakeover Page;
	Page.Page = TEXT("MiniGamePanel_Field");
	Page.Open = [](const FString&) { Open(TEXT("retail's chess page")); };
	Page.Close = [] { Close(TEXT("retail's page closed")); };
	Page.IsOpen = [](const FString&) { return S().bOpen; };
	S().PageId = FPersonalNewInterface::RegisterPage(MoveTemp(Page));
}

void Unregister()
{
	if (S().PageId != INDEX_NONE)
	{
		FPersonalNewInterface::Unregister(S().PageId);
		S().PageId = INDEX_NONE;
	}
	Reset();
}

void Reset()
{
	Close(TEXT("reset"));
}

void OnInterfaceSwitched()
{
	// Gvbz: chess closes at the switch (the window, or retail's page; the game goes on).
	Close(TEXT("the interface switch"));
	if (FPersonalNewInterface::IsRetailChessPageOpen(PersonalUIServerWindows::Binder()))
	{
		FPersonalNewInterface::CloseRetailChessPage(PersonalUIServerWindows::Binder());
		Log(TEXT("retail's chess page closed at the switch"));
	}
}

void Tick(float DeltaTime)
{
	FState& St = S();
	if (!FPersonalNewInterface::IsActive() && !St.TestSource.IsSet())
	{
		if (St.bOpen)
		{
			Reset();
		}
		return;
	}
	if (!St.bOpen)
	{
		return;
	}
	// The window's size follows the game (in a game: the buttons under the board).
	const bool bInGame = ReadNow().bActive;
	if ((bInGame != St.bInGameShown || !PersonalUIWindows::IsOpen(WindowId)) && PersonalUIWindows::HasLayer())
	{
		OpenWindow();
	}
	if (const TSharedPtr<SPersonalUIChess> C = Content())
	{
		C->Refresh();
	}
}

FString Describe()
{
	const FRetailChess V = ReadNow();
	return FString::Printf(TEXT("chess %s: %s, board 0x%08X, color %d, turn %d, selected %d,%d%s%s"), S().bOpen ? TEXT("open") : TEXT("closed"),
		V.bActive ? (V.bStarted ? TEXT("playing") : TEXT("joined")) : TEXT("not in a game"), uint32(V.Board), V.MyColor, V.TurnColor, V.SelX, V.SelY,
		V.bPending ? TEXT(", a move waiting") : TEXT(""), V.bStalemateOffered ? TEXT(", stalemate offered") : TEXT(""));
}

namespace
{
	FAutoConsoleCommand Command(TEXT("personal.UI.Chess"),
		TEXT("New interface, server windows run 2: the chess window. log; open; close; square <column 0-7> <row from the top 0-7>; resign; stalemate."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			if (Verb == TEXT("open")) Open(TEXT("console"));
			else if (Verb == TEXT("close")) Close(TEXT("console"));
			else if (Verb == TEXT("square") && Args.Num() > 2) SquareClicked(FCString::Atoi(*Args[1]), FCString::Atoi(*Args[2]));
			else if (Verb == TEXT("resign")) PressResign();
			else if (Verb == TEXT("stalemate")) PressStalemate();
			Log(TEXT("(console): ") + Describe());
		}));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window's content

void SPersonalUIChess::Construct(const FArguments& InArgs)
{
	ForceLook = InArgs._ForceLook;
	Build();
}

TSharedPtr<SPersonalUIChess> SPersonalUIChess::FindIn(const TSharedPtr<SWidget>& Content)
{
	if (!Content)
	{
		return nullptr;
	}
	if (Content->GetType() == FName(TEXT("SPersonalUIChess")))
	{
		return StaticCastSharedPtr<SPersonalUIChess>(Content);
	}
	FChildren* Children = Content->GetChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		if (const TSharedPtr<SPersonalUIChess> Found = FindIn(Children->GetChildAt(I)))
		{
			return Found;
		}
	}
	return nullptr;
}

TSharedPtr<SWidget> SPersonalUIChess::GetPiece(const FString& Name) const
{
	const TSharedPtr<SWidget>* P = Pieces.Find(Name);
	return P ? *P : nullptr;
}

TSharedPtr<SWidget> SPersonalUIChess::GetSquare(int32 Column, int32 RowFromTop) const
{
	const int32 I = RowFromTop * 8 + Column;
	return Squares.IsValidIndex(I) ? Squares[I] : nullptr;
}

TSharedPtr<SPersonalUIButton> SPersonalUIChess::GetButton(int32 Index) const
{
	return Buttons.IsValidIndex(Index) ? Buttons[Index] : nullptr;
}

FString SPersonalUIChess::ShapeNow() const
{
	using namespace PersonalUIChess;
	const FRetailChess V = ReadNow();
	FString Shape = FString::Printf(TEXT("%d%d%d|%d|%d,%d|"), V.bActive ? 1 : 0, V.bStarted ? 1 : 0, V.bStalemateOffered ? 1 : 0, V.MyColor, V.SelX, V.SelY);
	for (const int8 P : V.Squares)
	{
		Shape.AppendInt(P);
		Shape += TEXT(",");
	}
	return Shape;
}

void SPersonalUIChess::Refresh(bool bForce)
{
	const FString Shape = ShapeNow();
	if (bForce || Shape != BuiltShape || PersonalUIScale::Step() != BuiltStep)
	{
		Build();
	}
}

void SPersonalUIChess::Build()
{
	using namespace PersonalUIChess;
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	BuiltShape = ShapeNow();
	Pieces.Reset();
	Squares.Reset();
	Buttons.Reset();
	const FRetailChess V = ReadNow();
	const bool bInGame = V.bActive;
	const TSharedRef<SPersonalUIPxCanvas> Canvas = SNew(SPersonalUIPxCanvas);
	Canvas->SetSizePx(FIntPoint(Css(440.f, Step), Css(bInGame ? 526.f : 442.f, Step)));
	// The frame 404 by 400 at 18,40 in a game (18,20 not in one); the squares (44) from 44 across and 26 (24) under its top.
	const float FrameTop = bInGame ? 40.f : 20.f;
	const float BoardTop = FrameTop + (bInGame ? 26.f : 24.f);
	const TSharedRef<SWidget> Frame = SNew(PersonalUIChessData::SPersonalUIChessFrame);
	Canvas->Add(Frame, FIntRect(Css(18.f, Step), Css(FrameTop, Step), Css(422.f, Step), Css(FrameTop + 400.f, Step)));
	Pieces.Add(TEXT("frame"), Frame);
	const int32 MyColor = V.MyColor == 1 ? 1 : 0;
	for (int32 Row = 0; Row < 8; ++Row)
	{
		for (int32 Col = 0; Col < 8; ++Col)
		{
			const FIntPoint Sq = SquareAt(Col, Row, MyColor);
			const bool bLight = (Sq.X + Sq.Y) % 2 == 1;
			const int8 Piece = bInGame && V.Squares.IsValidIndex(Sq.Y * 8 + Sq.X) ? V.Squares[Sq.Y * 8 + Sq.X] : 0;
			const TSharedRef<PersonalUIChessData::SPersonalUIChessSquare> Square = SNew(PersonalUIChessData::SPersonalUIChessSquare).bLight(bLight).bInGame(bInGame).Piece(Piece)
				.bSelected_Lambda([Sq] { const FRetailChess Now = ReadNow(); return Now.bActive && Now.SelX == Sq.X && Now.SelY == Sq.Y; })
				.OnClicked(FSimpleDelegate::CreateLambda([Col, Row] { PersonalUIChess::SquareClicked(Col, Row); }));
			const int32 X = Css(44.f + 44.f * Col, Step), Y = Css(BoardTop + 44.f * Row, Step);
			Canvas->Add(Square, FIntRect(X, Y, Css(44.f + 44.f * (Col + 1), Step), Css(BoardTop + 44.f * (Row + 1), Step)));
			Squares.Add(Square);
		}
	}
	// The files above and under the board and the ranks at its sides, as the board is turned (small, gold).
	const FSlateFontInfo LabelFont = PersonalUIFonts::Font({false, 11.f, 14.f, 0.f});
	const int32 LabelH = Css(14.f, Step);
	for (int32 I = 0; I < 8; ++I)
	{
		const int32 X0 = Css(44.f + 44.f * I, Step), X1 = Css(44.f + 44.f * (I + 1), Step);
		for (const float Y : {BoardTop - 18.f, BoardTop + 352.f + 4.f})
		{
			Canvas->Add(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center).Visibility(EVisibility::HitTestInvisible)
				[SNew(STextBlock).Text(FText::FromString(FileLabel(I, MyColor))).Font(LabelFont).ColorAndOpacity(FSlateColor(LabelColor()))],
				FIntRect(X0, Css(Y, Step), X1, Css(Y, Step) + LabelH));
		}
		const int32 Y0 = Css(BoardTop + 44.f * I, Step), Y1 = Css(BoardTop + 44.f * (I + 1), Step);
		for (const float X : {26.f, 400.f})
		{
			Canvas->Add(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center).Visibility(EVisibility::HitTestInvisible)
				[SNew(STextBlock).Text(FText::FromString(RankLabel(I, MyColor))).Font(LabelFont).ColorAndOpacity(FSlateColor(LabelColor()))],
				FIntRect(Css(X, Step), Y0, Css(X + 14.f, Step), Y1));
		}
	}
	if (!bInGame)
	{
		// Not in a game: the text over the board's middle (the reference's wording).
		const TSharedRef<SWidget> Text = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center).Visibility(EVisibility::HitTestInvisible)
			[
				SNew(STextBlock).Text(FText::FromString(NotInGameText)).Font(PersonalUIFonts::Font(PersonalUIFonts::Body())).ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))
				.Justification(ETextJustify::Center).AutoWrapText(true).WrapTextAt(PersonalUIScale::Units(Css(260.f, Step)))
			];
		Canvas->Add(Text, FIntRect(Css(80.f, Step), Css(BoardTop + 130.f, Step), Css(360.f, Step), Css(BoardTop + 222.f, Step)));
		Pieces.Add(TEXT("text"), Text);
	}
	else
	{
		// Resign (96) at 14,480; Stalemate (Retract while offered, 106.5) at 319.5,480.
		const TSharedRef<SPersonalUIButton> Resign = SNew(SPersonalUIButton).Text(FText::FromString(TEXT("Resign"))).Color(EPersonalUIButtonColor::Red).FixedWidthPx(Css(96.f, Step))
			.ForceState(ForceLook.IsSet() ? TOptional<EPersonalUIButtonState>(EPersonalUIButtonState::Ready) : TOptional<EPersonalUIButtonState>())
			.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIChess::PressResign(); }));
		Canvas->Add(Resign, FIntRect(Css(14.f, Step), Css(480.f, Step), Css(110.f, Step), Css(512.f, Step)));
		Buttons.Add(Resign);
		const TSharedRef<SPersonalUIButton> Stalemate = SNew(SPersonalUIButton).Text(FText::FromString(V.bStalemateOffered ? TEXT("Retract") : TEXT("Stalemate")))
			.Color(EPersonalUIButtonColor::Red).FixedWidthPx(Css(106.5f, Step))
			.ForceState(ForceLook.IsSet() ? TOptional<EPersonalUIButtonState>(EPersonalUIButtonState::Ready) : TOptional<EPersonalUIButtonState>())
			.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIChess::PressStalemate(); }));
		Canvas->Add(Stalemate, FIntRect(Css(319.5f, Step), Css(480.f, Step), Css(426.f, Step), Css(512.f, Step)));
		Buttons.Add(Stalemate);
	}
	ChildSlot[Canvas];
}
